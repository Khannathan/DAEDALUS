#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <shellapi.h>
#include <string>
#include <vector>
namespace ui {
namespace fs = std::filesystem;
using std::wstring;
inline fs::path root() {
    wchar_t buf[32768] = {};
    GetModuleFileNameW(nullptr, buf, 32768);
    return fs::path(buf).parent_path();
}
constexpr COLORREF amber = RGB(255, 192, 80), warningRed = RGB(255, 92, 100);
constexpr COLORREF bg = RGB(14, 19, 27), panel = RGB(23, 31, 43), rim = RGB(45, 57, 73),
                   white = RGB(238, 245, 252), muted = RGB(168, 185, 204), mint = RGB(78, 237, 198),
                   orange = RGB(255, 169, 83);
inline void fill(HDC dc, int x, int y, int w, int h, COLORREF col) {
    RECT r{x, y, x + w, y + h};
    SetDCBrushColor(dc, col);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}
inline void txt(HDC dc, int x, int y, const wstring &text, int px, COLORREF c = white, int weight = 400,
                int width = 1000, bool mono = false) {
    HFONT f = CreateFontW(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, 0, mono ? L"Consolas" : L"Segoe UI");
    auto old = SelectObject(dc, f);
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    RECT r{x, y, x + width, y + px + 12};
    DrawTextW(dc, text.c_str(), -1, &r, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
    SelectObject(dc, old);
    DeleteObject(f);
}
inline wstring seconds(int ticks) {
    if (ticks < 0)
        return L"--";
    wchar_t buf[48];
    swprintf(buf, 48, L"%.3f s", ticks / 120.);
    return buf;
}
inline void blit(HDC dc, int x, int y, int width, int height, const void *bits, int sw, int sh) {
    BITMAPINFO bmi = {};
    auto &b = bmi.bmiHeader;
    b.biSize = sizeof(b);
    b.biWidth = sw;
    b.biHeight = -sh;
    b.biPlanes = 1;
    b.biBitCount = 32;
    b.biCompression = BI_RGB;
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchDIBits(dc, x, y, width, height, 0, 0, sw, sh, bits, &bmi, DIB_RGB_COLORS, SRCCOPY);
}
template <class Fn> void paint(HWND hwnd, int w, int h, Fn fn) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(hwnd, &ps);
    RECT r;
    GetClientRect(hwnd, &r);
    auto mem = CreateCompatibleDC(dc);
    auto bitmap = CreateCompatibleBitmap(dc, w, h);
    auto old = SelectObject(mem, bitmap);
    fill(mem, 0, 0, w, h, bg);
    fn(mem);
    SetStretchBltMode(dc, HALFTONE);
    SetBrushOrgEx(dc, 0, 0, nullptr);
    StretchBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, w, h, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bitmap);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}
inline HWND window(WNDPROC proc, const wchar_t *name, int width, int height) {
    SetProcessDPIAware();
    WNDCLASSW wc = {};
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"DaedalusNative";
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpfnWndProc = proc;
    RegisterClassW(&wc);
    RECT r;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    float scale =
        std::min({1.f, (r.right - r.left - 28) / float(width), (r.bottom - r.top - 65) / float(height)});
    RECT size = {0, 0, LONG(width * scale), LONG(height * scale)};
    DWORD style = WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
    AdjustWindowRect(&size, style, FALSE);
    HWND win = CreateWindowW(wc.lpszClassName, name, style, CW_USEDEFAULT, CW_USEDEFAULT,
                             size.right - size.left, size.bottom - size.top, nullptr, nullptr,
                             wc.hInstance, nullptr);
    if (win)
        ShowWindow(win, SW_SHOW);
    return win;
}
} // namespace ui
