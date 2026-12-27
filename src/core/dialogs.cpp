#include "dialogs.hpp"
#include <algorithm>
#include <commdlg.h>
#include <dwmapi.h>
#include <vector>

namespace
{
constexpr COLORREF kBack = RGB(0x24, 0x24, 0x29), kField = RGB(0x15, 0x15, 0x19), kText = RGB(0xf2, 0xf3, 0xf5);

std::string narrow(const std::wstring &w)
{
    std::string s((size_t)WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), (int)s.size(), nullptr, nullptr);
    return s;
}
std::wstring widen(const std::string &s)
{
    std::wstring w((size_t)MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
}
// over the middle of Discord, inside the screen
void center(HWND w, HWND discord)
{
    RECT r, d;
    GetWindowRect(w, &r);
    MONITORINFO m{};
    m.cbSize = sizeof m;
    GetMonitorInfoW(MonitorFromWindow(discord, MONITOR_DEFAULTTONEAREST), &m);
    if (!discord || IsIconic(discord) || !GetWindowRect(discord, &d))
        d = m.rcWork;
    const LONG cx = r.right - r.left, cy = r.bottom - r.top;
    const LONG x = std::clamp((d.left + d.right - cx) / 2, m.rcWork.left, std::max(m.rcWork.left, m.rcWork.right - cx));
    const LONG y = std::clamp((d.top + d.bottom - cy) / 2, m.rcWork.top, std::max(m.rcWork.top, m.rcWork.bottom - cy));
    SetWindowPos(w, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE);
    SetForegroundWindow(w);
}

struct Ask
{
    std::wstring text;
    HWND edit;
    HBRUSH back, field;
    bool done, ok;
};
LRESULT CALLBACK ask_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    auto *a = (Ask *)GetWindowLongPtrW(w, GWLP_USERDATA);
    if (a && (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLOREDIT))
    {
        const bool field = m == WM_CTLCOLOREDIT;
        SetTextColor((HDC)wp, kText);
        SetBkColor((HDC)wp, field ? kField : kBack);
        return (LRESULT)(field ? a->field : a->back);
    }
    if (m == WM_DRAWITEM)
    {
        const auto &d = *(const DRAWITEMSTRUCT *)lp;
        const bool main = d.CtlID == IDOK, down = d.itemState & ODS_SELECTED;
        HBRUSH face = CreateSolidBrush(main ? (down ? RGB(0x47, 0x52, 0xc4) : RGB(0x58, 0x65, 0xf2)) : down ? RGB(0x2e, 0x2e, 0x34) : RGB(0x3b, 0x3b, 0x43));
        HPEN edge = CreatePen(d.itemState & ODS_FOCUS ? PS_SOLID : PS_NULL, 1, kText);
        FillRect(d.hDC, &d.rcItem, a ? a->back : face);
        const HGDIOBJ b = SelectObject(d.hDC, face), p = SelectObject(d.hDC, edge);
        const int round = (int)(d.rcItem.bottom - d.rcItem.top) / 2;
        RoundRect(d.hDC, d.rcItem.left, d.rcItem.top, d.rcItem.right, d.rcItem.bottom, round, round);
        SelectObject(d.hDC, b), SelectObject(d.hDC, p);
        DeleteObject(face), DeleteObject(edge);
        wchar_t t[64];
        const int n = GetWindowTextW(d.hwndItem, t, 64);
        SetTextColor(d.hDC, kText), SetBkMode(d.hDC, TRANSPARENT);
        RECT r = d.rcItem;
        DrawTextW(d.hDC, t, n, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return TRUE;
    }
    if (a && (m == WM_CLOSE || (m == WM_COMMAND && HIWORD(wp) == BN_CLICKED && (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL))))
    {
        a->ok = m == WM_COMMAND && LOWORD(wp) == IDOK;
        if (a->ok)
        {
            a->text.resize((size_t)GetWindowTextLengthW(a->edit) + 1);
            a->text.resize((size_t)GetWindowTextW(a->edit, a->text.data(), (int)a->text.size()));
        }
        a->done = true;
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

struct Pick
{
    HWND discord;
    const std::function<void(uint32_t)> *live;
    uint32_t last;
};
constexpr UINT kRed = 706; // edit boxes of the colour dialog: red, green, blue (COLOR_RED in dlgs.h)
UINT_PTR CALLBACK pick_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_INITDIALOG)
    {
        SetPropW(w, L"BetterPhoenix", (HANDLE)((CHOOSECOLORW *)lp)->lCustData);
        SetTimer(w, 0xb0, 120, nullptr);
        center(w, ((Pick *)((CHOOSECOLORW *)lp)->lCustData)->discord);
    }
    else if (m == WM_TIMER && wp == 0xb0)
    {
        auto *p = (Pick *)GetPropW(w, L"BetterPhoenix");
        uint32_t c = 0;
        for (UINT i = 0; i < 3; i++)
        {
            BOOL ok;
            const UINT v = GetDlgItemInt(w, (int)(kRed + i), &ok, FALSE);
            if (!ok || v > 255) // being typed
                return TRUE;
            c = c << 8 | v;
        }
        if (p && c != p->last)
            p->last = c, (*p->live)(c);
        return TRUE;
    }
    else if (m == WM_DESTROY)
        KillTimer(w, 0xb0), RemovePropW(w, L"BetterPhoenix");
    return 0;
}
} // namespace

bool ask_text(HWND discord, const wchar_t *title, const wchar_t *question, const wchar_t *button, std::string &text)
{
    const HINSTANCE self = GetModuleHandleW(nullptr);
    WNDCLASSW c{};
    c.lpfnWndProc = ask_proc, c.hInstance = self, c.lpszClassName = L"BetterPhoenixAsk", c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.hbrBackground = CreateSolidBrush(kBack);
    if (!RegisterClassW(&c))
        DeleteObject(c.hbrBackground); // already there, with its own brush
    Ask a{{}, nullptr, CreateSolidBrush(kBack), CreateSolidBrush(kField), false, false};
    const UINT dpi = discord ? GetDpiForWindow(discord) : 96;
    auto px = [&](int v) { return MulDiv(v, (int)(dpi ? dpi : 96), 96); };
    RECT r{0, 0, px(440), px(132)};
    constexpr DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU, ex = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    AdjustWindowRectExForDpi(&r, style, FALSE, ex, dpi ? dpi : 96);
    HWND w = CreateWindowExW(ex, L"BetterPhoenixAsk", title, style, 0, 0, r.right - r.left, r.bottom - r.top, nullptr, nullptr, self, nullptr);
    if (!w)
        return false;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(w, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
    HFONT font = CreateFontW(-px(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    auto child = [&](const wchar_t *cls, const wchar_t *t, DWORD s, int x, int y, int cx, int cy, int id)
    {
        HWND h = CreateWindowExW(0, cls, t, WS_CHILD | WS_VISIBLE | s, px(x), px(y), px(cx), px(cy), w, (HMENU)(INT_PTR)id, self, nullptr);
        SendMessageW(h, WM_SETFONT, (WPARAM)font, TRUE);
        return h;
    };
    child(L"STATIC", question, SS_NOPREFIX, 16, 14, 408, 20, 0);
    a.edit = child(L"EDIT", widen(text).c_str(), WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 16, 42, 408, 26, 100);
    child(L"BUTTON", button, WS_TABSTOP | BS_OWNERDRAW, 220, 86, 100, 30, IDOK);
    child(L"BUTTON", L"Cancel", WS_TABSTOP | BS_OWNERDRAW, 328, 86, 96, 30, IDCANCEL);
    SendMessageW(a.edit, EM_SETLIMITTEXT, 2000, 0);
    SendMessageW(a.edit, EM_SETSEL, 0, -1);
    SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&a);
    center(w, discord);
    ShowWindow(w, SW_SHOW);
    SetForegroundWindow(w);
    SetFocus(a.edit);
    MSG m;
    while (!a.done && GetMessageW(&m, nullptr, 0, 0) > 0)
        if (!IsDialogMessageW(w, &m))
            TranslateMessage(&m), DispatchMessageW(&m);
    DestroyWindow(w);
    DeleteObject(font), DeleteObject(a.back), DeleteObject(a.field);
    if (discord)
        SetForegroundWindow(discord);
    if (a.ok)
        text = narrow(a.text);
    return a.ok;
}

bool ask_color(HWND discord, uint32_t &rgb, const std::function<void(uint32_t)> &live)
{
    static COLORREF custom[16] = {RGB(0x7c, 0x5c, 0xff), RGB(0x27, 0x80, 0xe6), RGB(0x1d, 0xb9, 0x54), RGB(0xe6, 0x49, 0x80), RGB(0xf5, 0x9f, 0x00), RGB(0xfa, 0x52, 0x52),
                                  RGB(0x12, 0xb8, 0x86), RGB(0x9c, 0x9c, 0xa8), RGB(0x1b, 0x1a, 0x26), RGB(0x10, 0x1a, 0x2b), RGB(0x12, 0x1f, 0x18), RGB(0x24, 0x14, 0x1c),
                                  RGB(0x1c, 0x1c, 0x1e), RGB(0x00, 0x00, 0x00), RGB(0xf6, 0xf6, 0xf8), RGB(0xf4, 0xec, 0xe0)};
    Pick p{discord, &live, rgb};
    CHOOSECOLORW c{};
    c.lStructSize = sizeof c, c.lpCustColors = custom, c.lpfnHook = pick_proc, c.lCustData = (LPARAM)&p;
    c.rgbResult = RGB(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255);
    c.Flags = CC_ANYCOLOR | CC_FULLOPEN | CC_RGBINIT | CC_ENABLEHOOK;
    const bool ok = ChooseColorW(&c);
    if (ok)
        rgb = (uint32_t)(GetRValue(c.rgbResult) << 16 | GetGValue(c.rgbResult) << 8 | GetBValue(c.rgbResult));
    if (discord)
        SetForegroundWindow(discord);
    return ok;
}

bool ask_file(const wchar_t *title, const wchar_t *filter, std::wstring &path)
{
    // an owner on top of everything, or the dialog could open behind Discord
    HWND top = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetForegroundWindow(top);
    std::vector<wchar_t> b(32768);
    OPENFILENAMEW o{};
    o.lStructSize = sizeof o, o.hwndOwner = top, o.lpstrFilter = filter, o.lpstrFile = b.data(), o.nMaxFile = (DWORD)b.size(), o.lpstrTitle = title;
    o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY | OFN_EXPLORER;
    const bool ok = GetOpenFileNameW(&o);
    if (top)
        DestroyWindow(top);
    if (ok)
        path = b.data();
    return ok;
}

std::string clipboard_text()
{
    std::string s;
    if (!OpenClipboard(nullptr))
        return s;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
        if (auto *p = (const wchar_t *)GlobalLock(h))
        {
            s = narrow(std::wstring(p, wcsnlen(p, GlobalSize(h) / 2)));
            GlobalUnlock(h);
        }
    CloseClipboard();
    return s;
}
