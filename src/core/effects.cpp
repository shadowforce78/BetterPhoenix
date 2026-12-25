// Pluie d'images par-dessus Discord : une fenetre transparente que la souris traverse, sur son propre thread.
#include "effects.hpp"
#include "gfx.h"
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#include <wincodec.h>

namespace
{
struct Request
{
    std::wstring image;
    int count, size;
};
struct Drop
{
    float x, y, vx, vy, a, va;
    const img *sprite;
};
constexpr size_t kMaxDrops = 400;

HWND g_discord, g_wnd;
DWORD g_tid;
HDC g_dc;
HBITMAP g_bmp;
img g_im;
std::vector<Drop> g_drops;
std::map<std::wstring, img> g_sprites; // « chemin|date|taille »

float rnd(float a, float b) { return a + (b - a) * (float)rand() / (float)RAND_MAX; }

bool decode(const wchar_t *path, std::vector<uint32_t> &px, UINT &w, UINT &h)
{
    IWICImagingFactory *f = nullptr;
    IWICBitmapDecoder *d = nullptr;
    IWICBitmapFrameDecode *frame = nullptr;
    IWICFormatConverter *c = nullptr;
    bool ok = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) &&
              SUCCEEDED(f->CreateDecoderFromFilename(path, nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &d)) &&
              SUCCEEDED(d->GetFrame(0, &frame)) && SUCCEEDED(f->CreateFormatConverter(&c)) &&
              SUCCEEDED(c->Initialize(frame, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                                      WICBitmapPaletteTypeCustom)) &&
              SUCCEEDED(c->GetSize(&w, &h)) && w && h && w <= 2048 && h <= 2048;
    if (ok)
    {
        px.resize((size_t)w * h);
        ok = SUCCEEDED(c->CopyPixels(nullptr, w * 4, w * h * 4, (BYTE *)px.data()));
    }
    for (IUnknown *u : {(IUnknown *)c, (IUnknown *)frame, (IUnknown *)d, (IUnknown *)f})
        if (u)
            u->Release();
    return ok;
}
const img *sprite(const std::wstring &path, int size)
{
    WIN32_FILE_ATTRIBUTE_DATA a{};
    GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a);
    std::wstring key = path + L"|" + std::to_wstring(a.ftLastWriteTime.dwLowDateTime) + L"|" + std::to_wstring(size);
    auto it = g_sprites.find(key);
    if (it != g_sprites.end())
        return &it->second;
    std::vector<uint32_t> px;
    UINT w, h;
    if (!decode(path.c_str(), px, w, h))
        return nullptr;
    if (g_sprites.size() > 64 && g_drops.empty())
    {
        for (auto &s : g_sprites)
            free(s.second.px);
        g_sprites.clear();
    }
    int big = (int)std::max(w, h);
    img s = img_resize(px.data(), (int)w, (int)h, std::max(1, (int)w * size / big), std::max(1, (int)h * size / big));
    return s.px ? &(g_sprites[key] = s) : nullptr;
}
bool area(RECT &r)
{
    POINT o{};
    if (!IsWindowVisible(g_discord) || IsIconic(g_discord) || !GetClientRect(g_discord, &r) || !ClientToScreen(g_discord, &o))
        return false;
    OffsetRect(&r, o.x, o.y);
    return r.right > r.left && r.bottom > r.top;
}
void add(const Request &q)
{
    RECT r;
    if (!area(r))
        return;
    UINT dpi = GetDpiForWindow(g_discord);
    float u = (float)(dpi ? dpi : 96) / 96.0f, w = (float)(r.right - r.left), h = (float)(r.bottom - r.top);
    const img *s[3];
    for (int i = 0; i < 3; i++) // trois tailles, pour donner de la profondeur
        if (!(s[i] = sprite(q.image, std::max(4, (int)((float)q.size * u * (0.7f + 0.3f * (float)i))))))
            return;
    for (int i = 0; i < q.count && g_drops.size() < kMaxDrops; i++)
        g_drops.push_back({rnd(0, w), rnd(-h * 0.8f, -60 * u), rnd(-60, 60) * u, rnd(150, 420) * u, rnd(-3, 3),
                           rnd(-3, 3), s[rand() % 3]});
}
void draw(float dt)
{
    RECT r;
    if (!area(r))
        return g_drops.clear();
    int w = r.right - r.left, h = r.bottom - r.top;
    if (g_im.w != w || g_im.h != h)
    {
        if (g_dc)
            DeleteDC(g_dc);
        if (g_bmp)
            DeleteObject(g_bmp);
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof bi.bmiHeader, w, -h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void *bits = nullptr;
        g_dc = CreateCompatibleDC(nullptr);
        g_bmp = CreateDIBSection(g_dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        g_im = {};
        if (!g_bmp)
            return g_drops.clear();
        SelectObject(g_dc, g_bmp);
        g_im = {w, h, (uint32_t *)bits};
    }
    memset(g_im.px, 0, (size_t)w * (size_t)h * 4);
    float g = 900.0f * (float)GetDpiForWindow(g_discord) / 96.0f;
    std::erase_if(g_drops,
                  [&](Drop &d)
                  {
                      d.vy += g * dt;
                      d.x += d.vx * dt;
                      d.y += d.vy * dt;
                      d.a += d.va * dt;
                      if (d.y > (float)(h + d.sprite->w + d.sprite->h))
                          return true;
                      img_draw_rot(&g_im, d.sprite, d.x, d.y, d.a, 255);
                      return false;
                  });
    GdiFlush();
    POINT p{r.left, r.top}, o{};
    SIZE s{w, h};
    BLENDFUNCTION b{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(g_wnd, nullptr, &p, &s, g_dc, &o, 0, &b, ULW_ALPHA);
    HWND prev = GetWindow(g_discord, GW_HWNDPREV); // juste au-dessus de Discord, pas des autres applis
    if (prev != g_wnd)
        SetWindowPos(g_wnd, prev ? prev : HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!IsWindowVisible(g_wnd))
        ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
}
void handle(const MSG &m)
{
    if (m.message == WM_APP && !m.hwnd)
    {
        Request *q = (Request *)m.lParam;
        add(*q);
        delete q;
    }
    else
        DispatchMessageW(&m);
}
DWORD WINAPI thread(void *ready)
{
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW c{};
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"BetterPhoenixEffets";
    RegisterClassW(&c);
    g_wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, c.lpszClassName, L"",
                            WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, c.hInstance, nullptr);
    srand(GetTickCount());
    MSG m;
    PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE); // cree la file de messages
    SetEvent((HANDLE)ready);
    while (GetMessageW(&m, nullptr, 0, 0) > 0)
    {
        handle(m);
        ULONGLONG last = GetTickCount64();
        while (!g_drops.empty())
        {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE))
                handle(m);
            ULONGLONG now = GetTickCount64();
            draw(std::min((float)(now - last) / 1000.0f, 0.05f));
            last = now;
            Sleep(12);
        }
        if (IsWindowVisible(g_wnd))
            ShowWindow(g_wnd, SW_HIDE);
    }
    return 0;
}
} // namespace

void effects_start(HWND discord)
{
    g_discord = discord;
    HANDLE ready = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (HANDLE t = CreateThread(nullptr, 0, thread, ready, 0, &g_tid))
    {
        WaitForSingleObject(ready, 3000);
        CloseHandle(t);
    }
}
void effects_rain(const std::filesystem::path &image, int count, int size)
{
    Request *q = new Request{image.wstring(), count, size};
    if (!g_tid || !PostThreadMessageW(g_tid, WM_APP, 0, (LPARAM)q))
        delete q;
}
