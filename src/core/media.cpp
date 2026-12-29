// Windows gives this through WinRT (GlobalSystemMediaTransportControlsSessionManager), for which our compiler has no headers.
// A WinRT object is a COM object: its functions are called by their place in its table. The places and the identifiers below
// come from windows.media.control.idl in the Windows SDK, and never change once published.
#include "media.hpp"
#include <algorithm>
#include <deque>
#include <mutex>
#include <windows.h>

namespace
{
using String = void *; // HSTRING
template <class F> F load(HMODULE m, const char *name) { return (F)(void *)GetProcAddress(m, name); }
struct Runtime
{
    HMODULE lib = LoadLibraryExW(L"combase.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HRESULT(WINAPI *init)(int) = load<HRESULT(WINAPI *)(int)>(lib, "RoInitialize");
    HRESULT(WINAPI *factory)(String, const GUID *, void **) = load<HRESULT(WINAPI *)(String, const GUID *, void **)>(lib, "RoGetActivationFactory");
    HRESULT(WINAPI *make)(const wchar_t *, UINT32, String *) = load<HRESULT(WINAPI *)(const wchar_t *, UINT32, String *)>(lib, "WindowsCreateString");
    HRESULT(WINAPI *free)(String) = load<HRESULT(WINAPI *)(String)>(lib, "WindowsDeleteString");
    const wchar_t *(WINAPI *read)(String, UINT32 *) = load<const wchar_t *(WINAPI *)(String, UINT32 *)>(lib, "WindowsGetStringRawBuffer");
    bool ready() const { return init && factory && make && free && read; }
} g_rt;

// ---- one object, freed with its variable
struct Object
{
    void *p = nullptr;
    Object() = default;
    Object(Object &&o) noexcept : p(o.p) { o.p = nullptr; }
    Object &operator=(Object &&o) noexcept { return std::swap(p, o.p), *this; }
    ~Object()
    {
        if (p)
            ((IUnknown *)p)->Release();
    }
    explicit operator bool() const { return p; }
    // calls the function at that place, after the six that every WinRT object starts with
    template <class... A> bool call(int place, A... a) const
    {
        return p && SUCCEEDED(((HRESULT(STDMETHODCALLTYPE *)(void *, A...))(*(void ***)p)[6 + place])(p, a...));
    }
    Object get(int place) const
    {
        Object o;
        return call(place, &o.p) ? std::move(o) : Object();
    }
    std::string text(int place) const
    {
        String s = nullptr;
        if (!call(place, &s) || !s)
            return {};
        UINT32 n = 0;
        const wchar_t *w = g_rt.read(s, &n);
        n = std::min(n, 300u);
        std::string r(n * 3, 0);
        r.resize(n ? WideCharToMultiByte(CP_UTF8, 0, w, (int)n, r.data(), (int)r.size(), nullptr, nullptr) : 0);
        g_rt.free(s);
        return r;
    }
    bool flag(int place) const
    {
        BYTE b = 0;
        return call(place, &b) && b;
    }
};
// The answer of an operation that takes time. Players answer in a few milliseconds, unless they are stuck.
constexpr GUID kAsyncInfo = {0x36, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
bool wait(const Object &operation)
{
    Object info;
    if (!operation || FAILED(((IUnknown *)operation.p)->QueryInterface(kAsyncInfo, &info.p)))
        return false;
    for (int i = 0; i < 100; i++, Sleep(i < 20 ? 2 : 20))
    {
        int status = 0; // 1: done
        if (!info.call(1, &status) || status > 1)
            return false;
        if (status == 1)
            return true;
    }
    info.call(3); // cancel
    return false;
}
constexpr int kResults = 2; // of an operation

constexpr GUID kManagerStatics = {0x2050c4ee, 0x11a0, 0x57de, {0xae, 0xd7, 0xc9, 0x7c, 0x70, 0x33, 0x82, 0x45}};
enum Manager { kGetSessions = 1 };
enum List { kGetAt, kGetSize };
enum Session { kApp, kPropertiesAsync, kPlayback = 3, kNext = 10, kPrevious = 11, kToggle = 14 };
enum Playback { kControls, kStatus };
enum Controls { kCanNext = 6, kCanPrevious = 7, kCanToggle = 10 };
enum Properties { kTitle, kArtist = 3 };
constexpr int kPlaying = 4;

Object manager()
{
    static constexpr wchar_t kName[] = L"Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager";
    String name = nullptr;
    Object factory;
    if (FAILED(g_rt.make(kName, sizeof kName / 2 - 1, &name)))
        return {};
    g_rt.factory(name, &kManagerStatics, &factory.p);
    g_rt.free(name);
    const Object asked = factory.get(0);
    return wait(asked) ? asked.get(kResults) : Object();
}
template <class F> void each_session(const Object &manager, F f)
{
    const Object list = manager.get(kGetSessions);
    UINT32 n = 0;
    list.call(kGetSize, &n);
    for (UINT32 i = 0; i < std::min(n, 8u); i++)
    {
        Object s;
        if (list.call(kGetAt, i, &s.p) && s)
            f(s, s.text(kApp));
    }
}
std::vector<Player> look(const Object &manager)
{
    std::vector<Player> all;
    each_session(manager, [&](const Object &s, const std::string &app)
    {
        const Object playback = s.get(kPlayback), controls = playback.get(kControls), asked = s.get(kPropertiesAsync);
        if (!playback || !wait(asked))
            return;
        const Object p = asked.get(kResults);
        int status = 0;
        playback.call(kStatus, &status);
        Player x{app, p.text(kTitle), p.text(kArtist), status == kPlaying, controls.flag(kCanToggle), controls.flag(kCanNext), controls.flag(kCanPrevious)};
        if (!x.title.empty())
            all.push_back(std::move(x));
    });
    return all;
}

std::mutex g_mutex;
std::deque<std::pair<std::string, MediaCommand>> g_commands;
HANDLE g_wake;
void (*g_changed)(const std::vector<Player> &);

DWORD WINAPI run(void *)
{
    if (!g_rt.ready() || FAILED(g_rt.init(1))) // 1: not tied to a window
        return 0;
    Object m;
    std::vector<Player> last;
    for (int soon = 0;; soon -= soon > 0)
    {
        if (!m || !m.get(kGetSessions)) // never asked, or gone since
            m = manager();
        if (m)
            if (auto now = look(m); now != last)
                g_changed(last = std::move(now));
        // a player needs a moment to obey: look several times after a command
        WaitForSingleObject(g_wake, soon ? 150 : 1000);
        std::deque<std::pair<std::string, MediaCommand>> todo;
        {
            std::lock_guard l(g_mutex);
            todo.swap(g_commands);
        }
        for (auto &[wanted, what] : todo)
            each_session(m, [&](const Object &s, const std::string &app)
            {
                if (app == wanted)
                    wait(s.get(what == MediaCommand::kNext ? kNext : what == MediaCommand::kPrevious ? kPrevious : kToggle));
            });
        if (!todo.empty())
            soon = 10;
    }
}
} // namespace

void media_start(void (*changed)(const std::vector<Player> &))
{
    g_changed = changed;
    g_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (HANDLE t = CreateThread(nullptr, 0, run, nullptr, 0, nullptr))
        CloseHandle(t);
}
void media_command(const std::string &app, MediaCommand what)
{
    {
        std::lock_guard l(g_mutex);
        if (g_commands.size() < 8)
            g_commands.emplace_back(app, what);
    }
    SetEvent(g_wake);
}
