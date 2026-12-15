#pragma once
#include <filesystem>
#include <fstream>
#include <array>
#include <sstream>
#include <algorithm>
namespace report {
namespace fs = std::filesystem;
struct Score {
    std::array<int, 3> ticks{}, end{};
    bool pass(int n) const { return ticks[n] >= 359 && ticks[n] <= 361 && end[n] > 0; }
    bool pass() const { return pass(0) && pass(1) && pass(2); }
    static Score read(const fs::path &dir) {
        Score s;
        std::ifstream data(dir / "results.tsv"), events(dir / "events.csv");
        std::string line, extra;
        if (!std::getline(events, line) || line != "fps,tick,event")
            throw std::runtime_error("Missing events");
        for (int n = 0; n < 3; ++n) {
            int fps;
            if (!(data >> fps >> s.ticks[n] >> s.end[n]) || fps != (30 << n) || s.ticks[n] < 1 ||
                s.ticks[n] > 960 || s.end[n] < -1 || s.end[n] == 0 || s.end[n] > 960)
                throw std::runtime_error("Bad measurements");
        }
        if (data >> extra)
            throw std::runtime_error("Unexpected rows");
        std::array<int, 3> opened{}, closed{}, finish{-1, -1, -1}, plate{}, last{};
        while (std::getline(events, line)) {
            std::istringstream row(line);
            char l, r;
            int fps, t;
            std::string action;
            if (!(row >> fps >> l >> t >> r >> action) || l != ',' || r != ',' || row >> extra)
                throw std::runtime_error("Bad event");
            int n = fps == 30 ? 0 : fps == 60 ? 1 : fps == 120 ? 2 : -1;
            if (n < 0 || t < 1 || t > 960 || t < last[n])
                throw std::runtime_error("Event order");
            last[n] = t;
            if (action == "plate.enter" && !plate[n])
                plate[n] = t;
            else if (action == "gate.open" && !opened[n])
                opened[n] = t;
            else if (action == "gate.closed" && !closed[n])
                closed[n] = t;
            else if (action == "finish" && finish[n] < 0)
                finish[n] = t;
            else if (action != "gate.contact")
                throw std::runtime_error("Unknown or duplicate event");
        }
        for (int n = 0; n < 3; n++)
            if (!plate[n] || plate[n] != opened[n] || closed[n] - opened[n] != s.ticks[n] ||
                finish[n] != s.end[n] || (finish[n] > 0 && finish[n] <= opened[n]))
                throw std::runtime_error("Mismatched events");
        auto file = dir / "gate.bmp";
        if (fs::file_size(file) != 54 + 960 * 540 * 4)
            throw std::runtime_error("Bad capture");
        return s;
    }
};
} // namespace report
