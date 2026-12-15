#pragma once
// Headless test adapter. Draw calls are observed, text is not rasterized on Linux.
using HWND = int;
using WPARAM = int;
using LPARAM = long long;
using LRESULT = int;
using UINT = int;
using HDC = uint32_t *;
using COLORREF = uint32_t;
#define CALLBACK
constexpr int WM_KEYDOWN = 1, WM_PAINT = 2, WM_ERASEBKGND = 3, WM_DESTROY = 4, VK_ESCAPE = 27,
              VK_TAB = 9;
inline void DestroyWindow(int) {
}
inline void PostQuitMessage(int) {
}
inline int DefWindowProcW(int, int, int, long long) {
    return 0;
}
namespace ui {
using std::wstring;
constexpr COLORREF mint = 0x4eedc6, amber = 0xffc050, warningRed = 0xff5c64, bg = 0x0e131b,
                   white = 0xeef5fc, muted = 0xa8b9cc, orange = 0xffa953, rim = 0x2d3949;
inline void blit(HDC dc, int, int, int, int, const void *source, int, int) {
    std::memcpy(dc, source, 1280 * 720 * 4);
}
inline void fill(HDC dc, int x, int y, int w, int h, COLORREF rgb) {
    for (int row = std::max(y, 0); row < std::min(y + h, 720); ++row)
        for (int col = std::max(x, 0); col < std::min(x + w, 1280); ++col)
            dc[row * 1280 + col] = rgb;
}
inline wstring seconds(int t) {
    wchar_t buf[40];
    swprintf(buf, 40, L"%.3f s", t / 120.);
    return buf;
}
inline void txt(HDC, int, int, const wstring &, int, COLORREF, int, int, bool) {
}
template <class F> void paint(int, int, int, F) {
}
} // namespace ui
