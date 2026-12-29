// The window: what is installed, what Discord is doing, and four buttons. The work is done on another thread, one task at a time.
#include "../common/release.hpp"
#include "loader.hpp"
#include "setup.hpp"
#include <algorithm>
#include <commctrl.h>
#include <dwmapi.h>
#include <functional>
#include <objidl.h>
#include <gdiplus.h>
#include <memory>
#include <shellapi.h>
#include <thread>
#include <windowsx.h>

namespace fs = std::filesystem;
namespace
{
    constexpr int kWidth = 460, kHeight = 396; // of the content, in units of 1/96 inch like every size here
    constexpr UINT kDone = WM_APP + 1;
    enum Id { kInstall = 100, kUpdate, kMods, kRemove };
    constexpr COLORREF kBack = RGB(30, 31, 34), kCard = RGB(43, 45, 49), kText = RGB(242, 243, 245), kSoft = RGB(181, 186, 193),
                       kPlain = RGB(62, 64, 72), kAccent = RGB(200, 72, 24), kDanger = RGB(176, 42, 46);

    HWND g_window, g_buttons[4];
    HFONT g_title, g_body, g_small;
    HICON g_icon;
    int g_dpi = 96, g_hot = -1;
    bool g_busy, g_watching, g_restart; // g_restart: Discord still has the files from before
    std::string g_version, g_newer; // installed; found on GitHub
    std::wstring g_state, g_message;

    struct Result
    {
        std::wstring message;
        std::string newer;
        bool updated = false; // the installed version opens its own window, and this one closes
    };

    int px(int v) { return MulDiv(v, g_dpi, 96); }
    Gdiplus::Color color(COLORREF c) { return {GetRValue(c), GetGValue(c), GetBValue(c)}; }
    COLORREF lighter(COLORREF c)
    {
        return RGB(std::min(255, GetRValue(c) + 18), std::min(255, GetGValue(c) + 18), std::min(255, GetBValue(c) + 18));
    }
    void rounded(HDC dc, const RECT &r, COLORREF c)
    {
        Gdiplus::Graphics g(dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const float d = (float)px(16), x = (float)r.left, y = (float)r.top, w = (float)(r.right - r.left) - 1, h = (float)(r.bottom - r.top) - 1;
        Gdiplus::GraphicsPath p;
        p.AddArc(x, y, d, d, 180, 90), p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90), p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
        Gdiplus::SolidBrush b(color(c));
        g.FillPath(&b, &p);
    }
    void write(HDC dc, const std::wstring &s, HFONT f, COLORREF c, int x, int y, int w, int h, UINT how = 0)
    {
        RECT r{px(x), px(y), px(x + w), px(y + h)};
        SelectObject(dc, f), SetTextColor(dc, c), SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, s.c_str(), (int)s.size(), &r, DT_NOPREFIX | how);
    }

    bool dev(const std::string &v) { return !v.empty() && !bp::is_version(v); }
    std::wstring label(int id)
    {
        switch (id)
        {
        case kInstall:
            return g_version.empty() ? L"Install" : g_watching ? L"Reinstall" : L"Start";
        case kUpdate:
            return g_newer.empty() ? L"Check for updates" : L"Update to " + wide(g_newer);
        case kMods:
            return L"Open mods folder";
        default:
            return L"Uninstall";
        }
    }
    void refresh()
    {
        const Target t = find();
        const fs::path exe = t.window ? t.exe : installed();
        std::wstring name = exe.parent_path().filename().wstring(), state; // phoenix-2.0.102170
        name = L"Discord " + (name.starts_with(L"phoenix-") ? name.substr(8) : L"");
        g_version = setup::installed_version(setup::places());
        g_watching = setup::watching(setup::places());
        if (exe.empty())
            state = L"Discord Phoenix was not found on this computer.";
        else if (t.window && already(t.pid))
            state = name + (g_restart ? L" is open. Restart it to finish." : L" is open, with mods.");
        else if (g_version.empty())
            state = name + L" was found.";
        else if (!g_watching)
            state = L"Paused: mods will not start with Discord.";
        else
            state = name + (t.window ? L" is open, without mods." : L" is closed. Mods will start with it.");
        if (!t.window)
            g_restart = false;
        const bool on[] = {!g_busy, !g_busy && !g_version.empty() && !dev(g_version), !g_busy && !g_version.empty(), !g_busy && !g_version.empty()};
        for (int i = 0; i < 4; i++)
        {
            wchar_t now[100] = L"";
            GetWindowTextW(g_buttons[i], now, 100);
            if (now != label(kInstall + i))
                SetWindowTextW(g_buttons[i], label(kInstall + i).c_str()), InvalidateRect(g_buttons[i], nullptr, FALSE);
            if (on[i] != (bool)IsWindowEnabled(g_buttons[i]))
                EnableWindow(g_buttons[i], on[i]), InvalidateRect(g_buttons[i], nullptr, FALSE);
        }
        if (state != g_state)
            g_state = state, InvalidateRect(g_window, nullptr, FALSE);
    }
    void message(const std::wstring &s)
    {
        g_message = s;
        InvalidateRect(g_window, nullptr, FALSE);
    }
    void work(const std::wstring &doing, std::function<Result()> task)
    {
        if (g_busy)
            return;
        g_busy = true;
        message(doing);
        refresh();
        std::thread([w = g_window, task = std::move(task)]
        {
            auto r = std::make_unique<Result>(task());
            if (PostMessageW(w, kDone, 0, (LPARAM)r.get()))
                (void)r.release();
        }).detach();
    }
    bool modded()
    {
        const Target t = find();
        return t.window && already(t.pid);
    }

    void look_for_update(bool asked)
    {
        work(L"Looking for updates...", [asked]
        {
            std::string version, why;
            Result r;
            if (!check_update(version, why))
                r.message = asked ? wide(why) : L"";
            else if (r.newer = version; !version.empty())
                r.message = L"Version " + wide(version) + L" is available.";
            else if (asked)
                r.message = L"You have the latest version.";
            return r;
        });
    }
    void get_newest(const std::wstring &doing)
    {
        work(doing, []
        {
            std::string version, why;
            if (!install_newest(version, why))
                return Result{wide(why), ""};
            DWORD code = 0;
            if (!setup::run(setup::places().home / L"BetterPhoenix.exe", L"--updated", 0, code))
                return Result{L"Version " + wide(version) + L" is installed. Close this window and open BetterPhoenix again.", ""};
            return Result{L"", "", true};
        });
    }
    void start()
    {
        work(L"Starting...", []
        {
            if (!setup::start_watcher(setup::places()))
                return Result{L"BetterPhoenix did not start. An antivirus may be blocking it.", ""};
            for (int i = 0; i < 50 && !setup::watching(setup::places()); i++)
                Sleep(100);
            return Result{L"Mods start with Discord again.", ""};
        });
    }
    void uninstall()
    {
        const TASKDIALOG_BUTTON b[] = {{10, L"Uninstall, keep my files\nYour mods, themes and settings stay for next time"},
                                       {11, L"Uninstall and remove my files\nYour mods, themes and settings go to the recycle bin"}};
        TASKDIALOGCONFIG c{};
        c.cbSize = sizeof c, c.hwndParent = g_window, c.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
        c.dwCommonButtons = TDCBF_CANCEL_BUTTON, c.pszWindowTitle = L"BetterPhoenix", c.pszMainInstruction = L"Uninstall BetterPhoenix?";
        c.pszContent = L"Discord itself is not changed.";
        c.pButtons = b, c.cButtons = 2, c.nDefaultButton = 10;
        int choice = 0;
        if (FAILED(TaskDialogIndirect(&c, &choice, nullptr, nullptr)) || (choice != 10 && choice != 11))
            return;
        const bool restart = modded();
        g_newer.clear();
        work(L"Uninstalling...", [restart, all = choice == 11]
        {
            std::string why;
            if (!setup::uninstall(setup::places(), all, why))
                return Result{wide(why), ""};
            return Result{restart ? L"Uninstalled. Mods stay in Discord until you restart it." : L"Uninstalled.", ""};
        });
    }
    void click(int id)
    {
        if (id == kInstall)
            g_version.empty() || g_watching ? get_newest(L"Downloading the latest version from GitHub...") : start();
        else if (id == kUpdate)
            g_newer.empty() ? look_for_update(true) : get_newest(L"Updating to " + wide(g_newer) + L"...");
        else if (id == kMods)
            ShellExecuteW(g_window, L"open", (setup::places().home / L"mods").c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        else if (id == kRemove)
            uninstall();
    }

    LRESULT CALLBACK button(HWND w, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR)
    {
        if (m == WM_MOUSEMOVE && g_hot != (int)id)
        {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, w, 0};
            TrackMouseEvent(&t);
            g_hot = (int)id, InvalidateRect(w, nullptr, FALSE);
        }
        else if (m == WM_MOUSELEAVE)
            g_hot = -1, InvalidateRect(w, nullptr, FALSE);
        else if (m == WM_SETCURSOR)
            return SetCursor(LoadCursorW(nullptr, IDC_HAND)), TRUE;
        return DefSubclassProc(w, m, wp, lp);
    }
    void draw_button(const DRAWITEMSTRUCT &d)
    {
        const bool off = d.itemState & ODS_DISABLED;
        const int id = (int)d.CtlID;
        COLORREF c = id == kInstall && g_newer.empty() && (g_version.empty() || !g_watching) ? kAccent : id == kUpdate && !g_newer.empty() ? kAccent : id == kRemove ? kDanger : kPlain;
        if (off)
            c = kCard;
        else if (g_hot == id && !(d.itemState & ODS_SELECTED))
            c = lighter(c);
        HBRUSH b = CreateSolidBrush(kBack);
        FillRect(d.hDC, &d.rcItem, b);
        DeleteObject(b);
        RECT r = d.rcItem;
        if ((d.itemState & ODS_FOCUS) && !(d.itemState & ODS_NOFOCUSRECT)) // seen only when the keyboard is used
        {
            rounded(d.hDC, r, kText);
            InflateRect(&r, -px(2), -px(2));
        }
        rounded(d.hDC, r, c);
        wchar_t s[100] = L"";
        GetWindowTextW(d.hwndItem, s, 100);
        SelectObject(d.hDC, g_body), SetBkMode(d.hDC, TRANSPARENT), SetTextColor(d.hDC, off ? RGB(128, 132, 142) : kText);
        DrawTextW(d.hDC, s, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    void paint(HDC dc)
    {
        RECT all;
        GetClientRect(g_window, &all);
        HBRUSH b = CreateSolidBrush(kBack);
        FillRect(dc, &all, b);
        DeleteObject(b);
        DrawIconEx(dc, px(24), px(22), g_icon, px(48), px(48), 0, nullptr, DI_NORMAL);
        write(dc, L"BetterPhoenix", g_title, kText, 86, 20, 350, 30);
        write(dc, L"Mods and themes for Discord Phoenix", g_body, kSoft, 86, 50, 350, 22);
        const RECT card{px(24), px(88), px(kWidth - 24), px(202)};
        rounded(dc, card, kCard);
        write(dc, g_version.empty() ? L"Not installed" : dev(g_version) ? L"Installed: development build" : L"Installed: version " + wide(g_version), g_body, kText, 40, 101, 380, 22,
              DT_SINGLELINE | DT_END_ELLIPSIS);
        write(dc, g_state, g_body, kSoft, 40, 125, 380, 22, DT_SINGLELINE | DT_END_ELLIPSIS);
        write(dc, g_message, g_body, kText, 40, 151, 380, 46, DT_WORDBREAK | DT_END_ELLIPSIS);
        write(dc, L"Not affiliated with Discord. Modifying the client is against its Terms of Service and may get an account banned: use a secondary account.", g_small, kSoft, 24, 344, 412, 40,
              DT_WORDBREAK | DT_CENTER);
    }
    void layout()
    {
        for (HFONT *f : {&g_title, &g_body, &g_small})
            if (*f)
                DeleteObject(*f);
        auto font = [](int size, int weight) { return CreateFontW(-px(size), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
        g_title = font(22, FW_SEMIBOLD), g_body = font(15, FW_NORMAL), g_small = font(12, FW_NORMAL);
        if (g_icon)
            DestroyIcon(g_icon);
        g_icon = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, px(48), px(48), 0);
        for (int i = 0; i < 4; i++)
            MoveWindow(g_buttons[i], px(24 + i % 2 * 211), px(220 + i / 2 * 56), px(201), px(44), TRUE);
    }
    SIZE outer(int dpi)
    {
        RECT r{0, 0, MulDiv(kWidth, dpi, 96), MulDiv(kHeight, dpi, 96)};
        AdjustWindowRectExForDpi(&r, (DWORD)GetWindowLongPtrW(g_window, GWL_STYLE), FALSE, 0, (UINT)dpi);
        return {r.right - r.left, r.bottom - r.top};
    }

    LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
    {
        switch (m)
        {
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) // Enter
                SendMessageW(GetFocus(), BM_CLICK, 0, 0);
            else if (HIWORD(wp) == BN_CLICKED && LOWORD(wp) >= kInstall)
                click(LOWORD(wp));
            return 0;
        case WM_DRAWITEM:
            draw_button(*(const DRAWITEMSTRUCT *)lp);
            return TRUE;
        case WM_TIMER:
            refresh();
            return 0;
        case kDone:
        {
            std::unique_ptr<Result> r((Result *)lp);
            if (r->updated)
                return DestroyWindow(w), 0;
            g_busy = false, g_newer = r->newer;
            message(r->message);
            refresh();
            InvalidateRect(g_window, nullptr, FALSE);
            for (HWND b : g_buttons)
                InvalidateRect(b, nullptr, FALSE);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT p;
            HDC dc = BeginPaint(w, &p), copy = CreateCompatibleDC(dc);
            RECT r;
            GetClientRect(w, &r);
            HBITMAP b = CreateCompatibleBitmap(dc, r.right, r.bottom);
            HGDIOBJ old = SelectObject(copy, b);
            paint(copy);
            BitBlt(dc, 0, 0, r.right, r.bottom, copy, 0, 0, SRCCOPY);
            SelectObject(copy, old), DeleteObject(b), DeleteDC(copy);
            EndPaint(w, &p);
            return 0;
        }
        case WM_DPICHANGED:
        {
            const RECT &r = *(const RECT *)lp;
            g_dpi = HIWORD(wp);
            SetWindowPos(w, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
            layout();
            InvalidateRect(w, nullptr, FALSE);
            return 0;
        }
        case WM_CLOSE:
            if (g_busy && !g_message.starts_with(L"Looking"))
                return 0; // files are being replaced
            DestroyWindow(w);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(w, m, wp, lp);
    }
} // namespace

int window_main(bool updated)
{
    HINSTANCE self = GetModuleHandleW(nullptr);
    ULONG_PTR gdi = 0;
    Gdiplus::GdiplusStartupInput start;
    Gdiplus::GdiplusStartup(&gdi, &start, nullptr);
    INITCOMMONCONTROLSEX cc{sizeof cc, ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&cc);
    setup::clean(setup::places());

    WNDCLASSEXW c{};
    c.cbSize = sizeof c, c.lpfnWndProc = procedure, c.hInstance = self, c.lpszClassName = L"BetterPhoenixSetup";
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW), c.hIcon = LoadIconW(self, MAKEINTRESOURCEW(1));
    RegisterClassExW(&c);
    g_window = CreateWindowExW(0, c.lpszClassName, L"BetterPhoenix", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 10, 10,
                               nullptr, nullptr, self, nullptr);
    if (!g_window)
        return 1;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(g_window, 20, &dark, sizeof dark);
    g_dpi = (int)GetDpiForWindow(g_window);
    for (int i = 0; i < 4; i++)
    {
        g_buttons[i] = CreateWindowExW(0, L"BUTTON", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0, 0, g_window, (HMENU)(INT_PTR)(kInstall + i), self, nullptr);
        SetWindowSubclass(g_buttons[i], button, (UINT_PTR)(kInstall + i), 0);
    }
    layout();
    if (updated)
    {
        g_restart = modded(); // Discord still has the files from before
        g_message = L"Version " + wide(kVersion) + L" is installed. " + (g_restart ? L"Restart Discord to use it." : L"Mods now start with Discord, every time.");
    }
    refresh();
    MONITORINFO screen{};
    screen.cbSize = sizeof screen;
    GetMonitorInfoW(MonitorFromWindow(g_window, MONITOR_DEFAULTTONEAREST), &screen);
    const SIZE s = outer(g_dpi);
    const RECT &a = screen.rcWork;
    SetWindowPos(g_window, nullptr, (a.left + a.right - s.cx) / 2, (a.top + a.bottom - s.cy) / 2, s.cx, s.cy, SWP_NOZORDER);
    ShowWindow(g_window, SW_SHOWNORMAL);
    SetFocus(g_buttons[0]);
    SetTimer(g_window, 1, 1500, nullptr);
    if (!updated && !g_version.empty() && !dev(g_version))
        look_for_update(false);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
        if (!IsDialogMessageW(g_window, &m))
            TranslateMessage(&m), DispatchMessageW(&m);
    return 0;
}
