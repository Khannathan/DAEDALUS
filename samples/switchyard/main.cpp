#include "replay.hpp"
#include "countdown.hpp"
#ifdef _WIN32
#include "../../studio/windows.hpp"
#include <chrono>
#include <thread>
using namespace ui;
using namespace yard;
World world;
Frame frame(1280, 720);
bool paused = false, overview = false;
void draw(HDC dc) {
    frame.draw(world, overview);
    blit(dc, 0, 0, 1280, 720, frame.rgb.data(), 1280, 720);
    fill(dc, 24, 24, 310, 87, bg);
    fill(dc, 24, 24, 4, 87, ui::mint);
    txt(dc, 46, 35, L"SWITCHYARD    /    01", 17, ui::mint, 700, 285, true);
    wstring hint = world.finish >= 0 ? L"Exit reached"
                   : world.y > 2.12  ? L"Reach the finish line"
                   : world.up()      ? L"Through the gate"
                   : world.open < 0  ? L"Roll onto the plate"
                                     : L"Reactivate the plate";
    txt(dc, 44, 56, hint, 26, white, 600);
    fill(dc, 1042, 24, 214, 87, bg);
    txt(dc, 1064, 35, world.up() ? L"GATE OPEN" : L"GATE CLOSED", 16, world.up() ? ui::mint : orange,
        700, 185, true);
    if (closingSoon(world)) {
        fill(dc, 24, 111, 310, 32, bg);
        fill(dc, 24, 111, 4, 32, ui::amber);
        txt(dc, 46, 113, L"Closing soon", 18, ui::amber, 700);
    }
    const auto bar = countdown(world);
    txt(dc, 1064, 54, world.up() ? seconds(bar.ticks) : L"STANDBY", 26, white, 600);
    fill(dc, 1064, 95, Countdown::width, 6, rim);
    if (bar.pixels)
        fill(dc, 1064, 95, bar.pixels, 6,
             bar.band == Band::mint    ? ui::mint
             : bar.band == Band::amber ? ui::amber
                                       : warningRed);
    fill(dc, 207, 656, 866, 42, bg);
    txt(dc, 227, 667,
        L"WASD / ARROWS   Roll      SPACE   Brake      TAB   View      R   Reset      P   Pause      "
        L"ESC   Exit",
        17, muted, 600, 826);
    if (world.finish >= 0 || paused) {
        fill(dc, 420, 285, 440, 142, bg);
        fill(dc, 420, 285, 440, 4, ui::mint);
        txt(dc, 454, 314, paused ? L"Simulation paused" : L"Run complete", 34, white, 700);
        txt(dc, 456, 374, paused ? L"P   Resume" : seconds(world.finish) + L"     /     R   Play again",
            20, ui::mint, 500, 375, true);
    }
}
LRESULT CALLBACK game(HWND w, UINT m, WPARAM k, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN:
        if (l & (1LL << 30))
            return 0;
        if (k == VK_ESCAPE)
            DestroyWindow(w);
        if (k == 'R') {
            world = World{};
            paused = false;
        }
        if (k == 'P')
            paused = !paused;
        if (k == VK_TAB)
            overview = !overview;
        return 0;
    case WM_PAINT:
        paint(w, 1280, 720, draw);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, k, l);
}
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argc > 1) {
        try {
            if (argc != 4 || wstring(argv[1]) != L"--replay")
                return 2;
            replay(argv[2], argv[3]);
            return 0;
        } catch (...) {
            return 3;
        }
    }
    LocalFree(argv);
    auto win = window(game, L"DAEDALUS   /   Switchyard", 1280, 720);
    if (!win)
        return 1;
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    double accumulator = 0;
    while (true) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                return 0;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        auto now = Clock::now();
        double elapsed = std::chrono::duration<double>(now - start).count();
        start = now;
        if (GetForegroundWindow() == win && !paused) {
            auto held = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; };
            int keys = (held('W') || held(VK_UP) ? Forward : 0) |
                       (held('S') || held(VK_DOWN) ? Back : 0) |
                       (held('A') || held(VK_LEFT) ? Left : 0) |
                       (held('D') || held(VK_RIGHT) ? Right : 0) | (held(VK_SPACE) ? Brake : 0);
            accumulator += std::min(.12, elapsed);
            while (accumulator >= 1. / Hz) {
                accumulator -= 1. / Hz;
                world.step(keys, accumulator < 1. / Hz, frameClock);
            }
        }
        InvalidateRect(win, nullptr, FALSE);
        UpdateWindow(win);
        std::this_thread::sleep_until(now + std::chrono::microseconds(16667));
    }
}
#else
int main(int argc, char **argv) {
    try {
        if (argc != 4 || std::string(argv[1]) != "--replay")
            return 2;
        yard::replay(argv[2], argv[3]);
        return 0;
    } catch (...) {
        return 3;
    }
}
#endif
