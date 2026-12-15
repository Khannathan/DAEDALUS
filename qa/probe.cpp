#include "spec.hpp"
#include <chrono>
#include <iostream>
#include <cstring>
#include "samples/switchyard/replay.hpp"
#include "samples/switchyard/countdown.hpp"
#ifdef _WIN32
#include "studio/windows.hpp"
#include <psapi.h>
#else
#include "record.hpp"
#endif

namespace capture {
static std::vector<std::string> labels;
static bool amberText;
void observe(HDC dc, int x, int y, const std::wstring &label, int size, COLORREF col = ui::white,
             int weight = 400, int width = 1000, bool mono = false) {
    std::string text;
    for (auto ch : label)
        text += ch >= 32 && ch <= 126 ? char(ch) : '?';
    labels.push_back(text);
    if (text == "Closing soon")
        amberText = col == ui::amber;
    ui::txt(dc, x, y, label, size, col, weight, width, mono);
}
} // namespace capture
using capture::observe;
#define txt observe
#ifdef _WIN32
#define wWinMain sampleEntry
#include "samples/switchyard/main.cpp"
#undef wWinMain
#else
#include "draw.inc"
#endif
#undef txt

namespace capture {
using namespace quality;
struct Surface {
    yard::Frame image{1280, 720};
#ifdef _WIN32
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP bits{};
    HGDIOBJ old{};
    void *buffer{};
    Surface() {
        BITMAPINFO bmi{};
        auto &b = bmi.bmiHeader;
        b.biSize = sizeof(b);
        b.biWidth = 1280;
        b.biHeight = -720;
        b.biPlanes = 1;
        b.biBitCount = 32;
        b.biCompression = BI_RGB;
        bits = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &buffer, nullptr, 0);
        need(dc && bits && buffer, "Cannot allocate Windows capture surface");
        old = SelectObject(dc, bits);
        need(old != nullptr, "Cannot select Windows capture surface");
    }
    ~Surface() {
        SelectObject(dc, old);
        DeleteObject(bits);
        DeleteDC(dc);
    }
    void finish() {
        GdiFlush();
        std::memcpy(image.rgb.data(), buffer, image.rgb.size() * 4);
    }
#else
    HDC dc = image.rgb.data();
    void finish() {}
#endif
    uint32_t at(int x, int y) const { return image.rgb[y * 1280 + x] & 0xffffff; }
};
void keypress(int key) {
    game({}, WM_KEYDOWN, key, 0);
}
void openPlate() {
    world.y = -3.;
    world.vy = 0;
    world.step(0, true, false);
    need(world.up() && world.open == world.tick, "Pressure plate failed");
}
void advance(int n, bool fault = false) {
    for (int i = 0; i < n; i++)
        world.step(0, (i + 1) % 4 == 0, fault);
}
void setup(std::string name) {
    world = World{};
    paused = false;
    openPlate();
    if (name == "fixture") {
        advance(360, true);
        return;
    }
    if (name == "opened")
        return;
    if (name == "before") {
        advance(239);
        return;
    }
    advance(240);
    if (name == "onset")
        return;
    if (name == "last") {
        advance(119);
        return;
    }
    if (name == "closed") {
        advance(120);
        return;
    }
    if (name == "paused" || name == "reset") {
        keypress('P');
        need(paused, "Pause ignored");
        if (name == "reset") {
            keypress('R');
            need(world.open < 0 && !paused && world.tick == 0, "Reset failed");
        }
        return;
    }
    // Deterministic approach near the gate. Only the game can update its crossing history.
    advance(39);
    world.y = 2.115;
    world.vy = 0.9;
    world.step(yard::Forward, true, false);
    need(world.y > 2.12 && world.finish < 0, "Did not cross the gate");
    if (name == "crossed")
        return;
    // Reverse from just beyond the threshold. Never inject crossing state.

    for (int n = 0; n < 20; n++)
        world.step(yard::Back, true, false);
    need(world.y < 2.12 && world.up(), "Did not reverse");
    if (name == "reverse")
        return;
    advance(60);
    need(!world.up(), "Gate did not close before reactivation");
    openPlate();
    advance(240);
}
void invariants() {
    for (int fps : {30, 60, 120}) {
        world = World{};
        openPlate();
        for (int t = 360; t >= 0; --t) {
            auto b = yard::countdown(world);
            need(b.ticks == t && b.pixels == width(t) &&
                     int(b.band) == (t == 0     ? 0
                                     : t < 90   ? 1
                                     : t <= 180 ? 2
                                                : 3) &&
                     world.up() == (t > 0),
                 "Countdown mismatch at " + std::to_string(t) + " ticks, " + std::to_string(fps) +
                     " FPS");
            world.step(0, (361 - t) % (120 / fps) == 0, false);
        }
    }
    world = World{};
    openPlate();
    advance(240);
    world.step(yard::Reset, true, false);
    need(!world.up() && world.tick == 0 && yard::countdown(world).pixels == 0,
         "Simulation reset failed");
}
int probe(fs::path out, bool images) {
    fs::create_directories(out);
    Surface surface;
    std::ofstream file(out / "frames.txt", std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    for (auto &s : scenes)
        for (int cam : {0, 1}) {
            setup(s.name);
            overview = false;
            if (cam)
                keypress(VK_TAB);
            labels.clear();
            amberText = false;
            auto start = std::chrono::steady_clock::now();
            draw(surface.dc);
            surface.finish();
            auto us = std::chrono::duration_cast<std::chrono::microseconds>(
                          std::chrono::steady_clock::now() - start)
                          .count();
            auto b = yard::countdown(world);
            FrameInfo f;
            f.id = key(s, cam);
            f.ticks = b.ticks;
            f.paused = paused;
            f.gate = world.up();
            f.us = int(us);
            f.labels = labels;
            f.warning = std::find(labels.begin(), labels.end(), "Closing soon") != labels.end();
            f.valid = overview == bool(cam) && (!f.warning || amberText);
            auto first = surface.at(1064, 97);
            f.band = first == 0x4eedc6   ? "mint"
                     : first == 0xffc050 ? "amber"
                     : first == 0xff5c64 ? "red"
                     : first == 0x2d3949 ? "empty"
                                         : "other";
            for (int x = 0; x < 170; x++) {
                auto pixel = surface.at(1064 + x, 97);
                if (pixel != 0x2d3949)
                    f.pixels++;
                for (int y = 95; y < 101; y++)
                    if (surface.at(1064 + x, y) != (x < width(s.ticks) ? first : 0x2d3949u))
                        f.valid = 0;
            }
            if (f.warning && surface.at(25, 120) != 0xffc050)
                f.valid = 0;
#ifdef _WIN32
            if (f.warning) {
                int ink = 0;
                for (int y = 111; y < 143; y++)
                    for (int x = 32; x < 334; x++) {
                        auto px = surface.at(x, y);
                        if ((px >> 16) > 180 && ((px >> 8) & 255) > 120 && (px & 255) < 145)
                            ++ink;
                    }
                if (ink < 12)
                    f.valid = 0;
            }
#endif
            if (std::string(s.name) == "paused" &&
                std::find(labels.begin(), labels.end(), "Simulation paused") == labels.end())
                f.valid = 0;
            if (f.paused) {
                auto prior = surface.image.rgb;
                auto tick = world.tick;
                draw(surface.dc);
                surface.finish();
                if (prior != surface.image.rgb || tick != world.tick)
                    f.valid = 0;
                keypress('P');
                if (paused)
                    f.valid = 0;
            }
            if (images)
                surface.image.save(out / (f.id + ".bmp"));
            file << f.encode();
        }
    invariants();
    size_t peak = 0;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pm{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm)))
        peak = pm.PeakWorkingSetSize / 1024;
#endif
    file << "PEAK_KIB " << peak << "\n";
    file.close();
    std::cout << "Captured 22 views. Countdown and simulation reset checks passed.\n";
    return 0;
}
} // namespace capture
#ifdef _WIN32
int wmain(int argc, wchar_t **argv) try {
#else
int main(int argc, char **argv) try {
#endif
    if (argc != 2 && !(argc == 3 && fs::path(argv[2]) == "--measure-only"))
        return 2;
    return capture::probe(argv[1], argc == 2);
} catch (const std::exception &e) {
    std::cerr << "Probe failure: " << e.what() << "\n";
    return 1;
}
