#include "glass.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <d3d11.h>
#include <dcomp.h>
#include <mutex>
#include <vector>
#include <wincodec.h>

namespace fs = std::filesystem;
namespace
{
constexpr UINT kMaxPicture = 2560;   // longest side once decoded: 16 MB of video memory at most for a 16:10 picture
constexpr UINT kMaxSource = 16384;   // same limit for the file, before anything is allocated
constexpr LONG kMinWidth = 400, kMinHeight = 300; // smaller windows are menus and tooltips
template <class T> void drop(T *&p)
{
    if (p)
        p->Release();
    p = nullptr;
}

bp::Offsets g_o;
HWND g_discord;
DWORD g_thread; // Discord's interface thread
std::function<void(const std::string &)> g_log;
std::function<void()> g_changed;

// ---- themes thread only
struct Layer
{
    HWND window;
    IDCompositionTarget *target;
    IDCompositionVisual *visual;
    LONG w, h;
};
ID3D11Device *g_d3d;
ID3D11DeviceContext *g_context;
IDCompositionDevice *g_device;
IDCompositionSurface *g_surface;
UINT g_w, g_h;
std::vector<Layer> g_layers;
std::string g_seen; // picture on screen: path and date
bool g_refused;     // said once: this Discord does not draw as expected

// ---- shared
std::mutex g_lock;
std::vector<HWND> g_ready;   // windows with a layer
std::vector<HWND> g_open;    // windows this code made transparent
std::atomic<bool> g_closed{true}; // Discord's windows are opaque: the layers can go

bool fail(const char *what, HRESULT r)
{
    char b[160];
    snprintf(b, sizeof b, "picture behind Discord: %s (%08lx)", what, (unsigned long)r);
    g_log(b);
    return false;
}

bool decode(const fs::path &path, std::vector<uint32_t> &px, UINT &w, UINT &h)
{
    IWICImagingFactory *f = nullptr;
    IWICBitmapDecoder *d = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICBitmapScaler *s = nullptr;
    IWICFormatConverter *c = nullptr;
    HRESULT r = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f));
    if (SUCCEEDED(r))
        r = f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d);
    if (SUCCEEDED(r))
        r = d->GetFrame(0, &frame);
    if (SUCCEEDED(r))
        r = frame->GetSize(&w, &h);
    if (SUCCEEDED(r) && (!w || !h || w > kMaxSource || h > kMaxSource))
        r = E_INVALIDARG;
    if (SUCCEEDED(r))
    {
        const double k = std::min(1.0, (double)kMaxPicture / std::max(w, h));
        w = std::max(1u, (UINT)(w * k)), h = std::max(1u, (UINT)(h * k));
        r = f->CreateBitmapScaler(&s);
    }
    if (SUCCEEDED(r))
        r = s->Initialize(frame, w, h, WICBitmapInterpolationModeFant);
    if (SUCCEEDED(r))
        r = f->CreateFormatConverter(&c);
    if (SUCCEEDED(r))
        r = c->Initialize(s, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(r))
    {
        px.resize((size_t)w * h);
        r = c->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE *)px.data());
    }
    drop(c), drop(s), drop(frame), drop(d), drop(f);
    return SUCCEEDED(r) || fail("the file cannot be decoded", r);
}

bool device()
{
    if (g_device && SUCCEEDED(g_d3d->GetDeviceRemovedReason()))
        return true;
    drop(g_surface), drop(g_device), drop(g_context), drop(g_d3d);
    HRESULT r = E_FAIL;
    for (D3D_DRIVER_TYPE t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP})
        if (SUCCEEDED(r = D3D11CreateDevice(nullptr, t, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &g_d3d, nullptr, &g_context)))
            break;
    if (FAILED(r))
        return fail("no Direct3D device", r);
    IDXGIDevice *x = nullptr;
    r = g_d3d->QueryInterface(IID_PPV_ARGS(&x));
    if (SUCCEEDED(r))
        r = DCompositionCreateDevice(x, IID_PPV_ARGS(&g_device));
    drop(x);
    return SUCCEEDED(r) || fail("no DirectComposition device", r);
}

bool upload(const std::vector<uint32_t> &px, UINT w, UINT h)
{
    IDCompositionSurface *s = nullptr;
    ID3D11Texture2D *t = nullptr;
    POINT at{};
    HRESULT r = g_device->CreateSurface(w, h, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_ALPHA_MODE_PREMULTIPLIED, &s);
    if (SUCCEEDED(r))
        r = s->BeginDraw(nullptr, IID_PPV_ARGS(&t), &at);
    if (SUCCEEDED(r))
    {
        const D3D11_BOX b{(UINT)at.x, (UINT)at.y, 0, (UINT)at.x + w, (UINT)at.y + h, 1};
        g_context->UpdateSubresource(t, 0, &b, px.data(), w * 4, 0);
        drop(t);
        r = s->EndDraw();
    }
    if (FAILED(r))
    {
        drop(s);
        return fail("the picture cannot be sent to the graphics card", r);
    }
    drop(g_surface);
    g_surface = s, g_w = w, g_h = h;
    return true;
}

// Covers the window and keeps the proportions, as "background-size: cover" does
bool place(Layer &l)
{
    RECT r;
    if (!GetClientRect(l.window, &r) || r.right < 1 || r.bottom < 1 || (r.right == l.w && r.bottom == l.h))
        return false;
    l.w = r.right, l.h = r.bottom;
    const float k = std::max((float)l.w / (float)g_w, (float)l.h / (float)g_h);
    const D2D_MATRIX_3X2_F m{{{k, 0, 0, k, ((float)l.w - k * (float)g_w) / 2, ((float)l.h - k * (float)g_h) / 2}}};
    l.visual->SetTransform(m);
    return true;
}

// The state of a window, as Discord's own window procedure finds it. Null unless it holds the handle of that window.
uint64_t *state(HWND w, uint8_t &kind)
{
    const auto p = (uint64_t *)GetWindowLongPtrW(w, GWLP_USERDATA);
    uint64_t inner = 0, handle = 0;
    const HANDLE me = GetCurrentProcess();
    const bool ok = p && ReadProcessMemory(me, p, &inner, 8, nullptr) && inner &&
                    ReadProcessMemory(me, (void *)(inner + g_o.glass_hwnd), &handle, 8, nullptr) && handle == (uint64_t)w &&
                    ReadProcessMemory(me, (void *)(inner + g_o.glass_kind), &kind, 1, nullptr) && kind <= 4;
    return ok ? p : nullptr;
}

bool eligible(HWND w)
{
    wchar_t c[32];
    RECT r;
    uint8_t kind;
    const bool window = IsWindowVisible(w) && GetClassNameW(w, c, 32) && !wcscmp(c, L"Zed::Window") && GetWindowThreadProcessId(w, nullptr) == g_thread &&
           (w == g_discord || (GetClientRect(w, &r) && r.right >= kMinWidth && r.bottom >= kMinHeight));
    if (!window)
        return false;
    std::lock_guard k(g_lock);
    if (std::find(g_open.begin(), g_open.end(), w) != g_open.end())
        return true;
    if (state(w, kind)) // those that Discord itself makes transparent are left alone
        return kind == 0;
    if (w == g_discord && !g_refused)
        fail("the state of Discord's window was not recognised", S_OK), g_refused = true;
    return false;
}

bool attach(HWND w)
{
    // A window has two places for DirectComposition: over and under. Ours is under, which only makes sense if Discord
    // has the other one. If it is free, Discord draws in another way and our picture would cover it.
    IDCompositionTarget *t = nullptr;
    HRESULT r = g_device->CreateTargetForHwnd(w, TRUE, &t);
    if (SUCCEEDED(r))
    {
        drop(t);
        if (!g_refused)
            fail("this Discord does not draw its window with DirectComposition", S_OK);
        g_refused = true;
        return false;
    }
    Layer l{w, nullptr, nullptr, 0, 0};
    r = g_device->CreateTargetForHwnd(w, FALSE, &l.target);
    if (SUCCEEDED(r))
        r = g_device->CreateVisual(&l.visual);
    if (SUCCEEDED(r))
        r = l.visual->SetContent(g_surface);
    if (SUCCEEDED(r))
        r = l.target->SetRoot(l.visual);
    if (FAILED(r))
    {
        drop(l.visual), drop(l.target);
        if (!g_refused)
            fail("no room behind Discord's window", r);
        g_refused = true;
        return false;
    }
    l.visual->SetBitmapInterpolationMode(DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
    place(l);
    g_layers.push_back(l);
    return true;
}

void detach(Layer &l)
{
    if (l.target)
        l.target->SetRoot(nullptr);
    drop(l.visual), drop(l.target);
}

void publish()
{
    std::lock_guard k(g_lock);
    g_ready.clear();
    for (auto &l : g_layers)
        g_ready.push_back(l.window);
}

// Follows the windows of Discord: new ones, closed ones, and their size
void update()
{
    if (g_seen.empty() || !g_surface)
        return;
    bool added = false, moved = false;
    const size_t before = g_layers.size();
    std::erase_if(g_layers, [](Layer &l) { return !IsWindow(l.window) && (detach(l), true); });
    const bool closed = g_layers.size() != before;
    for (auto &l : g_layers)
        moved |= place(l);
    if (!g_refused)
        for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"Zed::Window", nullptr));)
            if (eligible(w) && std::none_of(g_layers.begin(), g_layers.end(), [&](const Layer &l) { return l.window == w; }))
                added |= attach(w);
    if (added || moved || closed)
        g_device->Commit();
    if (added || closed)
        publish();
    if (added)
        g_changed();
}
void CALLBACK event(HWINEVENTHOOK, DWORD, HWND w, LONG object, LONG child, DWORD, DWORD)
{
    if (w && object == OBJID_WINDOW && child == CHILDID_SELF && GetAncestor(w, GA_PARENT) == GetDesktopWindow())
        update();
}

void clear()
{
    for (auto &l : g_layers)
        detach(l);
    g_layers.clear();
    if (g_device)
        g_device->Commit();
    drop(g_surface);
    g_seen.clear();
}

// ---- Discord's interface thread
bool change(uint64_t base, HWND w, uint8_t from, uint8_t to)
{
    uint8_t kind = 0xff;
    uint64_t *p = state(w, kind);
    if (!p || kind != from)
        return false;
    ((void (*)(uint64_t *, uint32_t))(base + g_o.glass_set))(p, to);
    return true;
}
} // namespace

void glass_start(const bp::Offsets &o, HWND discord, std::function<void(const std::string &)> log, std::function<void()> changed)
{
    g_o = o, g_discord = discord, g_log = std::move(log), g_changed = std::move(changed);
    g_thread = GetWindowThreadProcessId(discord, nullptr);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (!o.glass_set)
        return;
    const DWORD pid = GetCurrentProcessId();
    SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_SHOW, nullptr, event, pid, 0, WINEVENT_OUTOFCONTEXT);
    SetWinEventHook(EVENT_OBJECT_LOCATIONCHANGE, EVENT_OBJECT_LOCATIONCHANGE, nullptr, event, pid, 0, WINEVENT_OUTOFCONTEXT);
}

bool glass_show(const fs::path &picture)
{
    if (picture.empty() || !g_o.glass_set)
    {
        // the layers stay until Discord's windows are opaque again: see glass_wait
        std::lock_guard k(g_lock);
        g_ready.clear();
        return false;
    }
    std::error_code ec;
    const auto s = picture.u8string();
    const std::string key = std::string(s.begin(), s.end()) + "|" + std::to_string((long long)fs::last_write_time(picture, ec).time_since_epoch().count());
    if (key != g_seen || !g_surface || FAILED(g_d3d->GetDeviceRemovedReason()))
    {
        std::vector<uint32_t> px;
        UINT w = 0, h = 0;
        const bool ok = decode(picture, px, w, h);
        for (auto &l : g_layers)
            detach(l);
        g_layers.clear();
        if (g_device)
            g_device->Commit();
        if (!ok || !device() || !upload(px, w, h))
        {
            g_seen.clear(), publish();
            return false;
        }
        g_seen = key;
    }
    g_closed = false;
    update();
    publish(); // it was emptied if the picture was taken away for a moment
    const bool ok = std::any_of(g_layers.begin(), g_layers.end(), [](const Layer &l) { return l.window == g_discord; });
    if (!ok)
    {
        std::lock_guard k(g_lock);
        g_ready.clear();
    }
    return ok;
}

DWORD glass_wait(HANDLE h, DWORD ms)
{
    const DWORD n = h ? 1 : 0, r = MsgWaitForMultipleObjects(n, &h, FALSE, ms, QS_ALLINPUT);
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
        DispatchMessageW(&m);
    if (g_closed && !g_layers.empty())
        clear();
    return n && r == WAIT_OBJECT_0 ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}

bool glass_open(uint64_t base)
{
    std::lock_guard k(g_lock);
    auto opened = [](HWND w) { return std::find(g_open.begin(), g_open.end(), w) != g_open.end(); };
    std::erase_if(g_open, [](HWND w) { return !IsWindow(w); });
    for (HWND w : g_ready)
        if (!opened(w) && change(base, w, 0, 1))
            g_open.push_back(w);
    return opened(g_discord) && std::find(g_ready.begin(), g_ready.end(), g_discord) != g_ready.end();
}

void glass_close(uint64_t base)
{
    std::lock_guard k(g_lock);
    for (HWND w : g_open)
        change(base, w, 1, 0);
    g_open.clear();
    g_closed = g_ready.empty();
}
