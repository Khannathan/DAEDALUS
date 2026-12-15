#pragma once
#include "clock.hpp"
#include "render.hpp"
#include <iomanip>
#include <sstream>
namespace fs = std::filesystem;
namespace yard {
std::vector<int> load(const fs::path &route) {
    std::ifstream in(route);
    std::vector<int> input;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream row(line);
        int n, k;
        std::string tail;
        if (!(row >> n >> k) || n < 1 || n > 2400 || k < 0 || k > 31 || row >> tail ||
            input.size() + n > 2400)
            throw std::runtime_error("Invalid replay");
        input.insert(input.end(), n, k);
    }
    if (input.size() != 960)
        throw std::runtime_error("Expected 960 input ticks");
    return input;
}
void replay(const fs::path &route, const fs::path &dest) {
    auto input = load(route);
    fs::create_directories(dest);
    auto emit = [&](const char *name) {
        std::ofstream file(dest / name, std::ios::binary);
        file.exceptions(std::ios::failbit | std::ios::badbit);
        return file;
    };
    auto log = emit("events.csv");
    log << "fps,tick,event\n";
    auto results = emit("results.tsv");
    for (int fps : {30, 60, 120}) {
        World a;
        bool shot = false;
        for (int k : input) {
            a.step(k, (a.tick + 1) % (Hz / fps) == 0, frameClock);
            if (fps == 120 && a.open >= 0 && a.tick - a.open == 240) {
                Frame f;
                f.draw(a);
                f.save(dest / "gate.bmp");
                shot = true;
            }
        }
        if (fps == 120 && !shot)
            throw std::runtime_error("Missing activation");
        for (auto &e : a.events)
            log << fps << ',' << e.tick << ',' << e.action << '\n';
        int ticks = (a.close > a.open && a.open >= 0) ? a.close - a.open : -1;
        results << fps << ' ' << ticks << ' ' << a.finish << '\n';
    }
    results.close();
    log.close();
}
} // namespace yard
