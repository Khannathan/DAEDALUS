#pragma once
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace yard {
constexpr int Hz = 120, duration = 3 * Hz;
enum Keys { Forward = 1, Back = 2, Left = 4, Right = 8, Brake = 16, Reset = 32 };
struct Event {
    int tick;
    std::string action;
};
struct World {
    double x = 0, y = -6.6, vx = 0, vy = 0, roll = 0;
    int tick = 0, open = -1, close = -1, finish = -1, frames = 0;
    bool plate = false, blocked = false, through = false;
    std::vector<Event> events;
    bool up() const { return open >= 0 && close < open; }
    double remaining() const { return up() ? (duration - tick + open) / double(Hz) : 0; }
    void event(const char *tag) { events.push_back({tick, tag}); }
    void step(int keys, bool rendered, bool fixture) {
        if (keys & Reset) {
            *this = World();
            event("reset");
            return;
        }
        ++tick;
        if (up()) {
            if (rendered)
                ++frames;
            if (fixture ? frames >= 180 : tick - open >= duration) {
                close = tick;
                event("gate.closed");
                if (std::abs(y - 1.35) < 0.81)
                    y = y > 1.35 ? 2.17 : 0.53;
            }
        }
        if (finish >= 0)
            return;
        double ax = !!(keys & Right) - !!(keys & Left), ay = !!(keys & Forward) - !!(keys & Back);
        double speed = 6.5 / std::max(1., std::hypot(ax, ay));
        double blend = keys & Brake ? .25 : .065;
        if (keys & Brake)
            ax = ay = 0;
        vx += (ax * speed - vx) * blend;
        vy += (ay * speed - vy) * blend;
        auto solid = [&](double a, double b) {
            if (std::abs(a) > 4.54 || std::abs(b) > 8.04)
                return true;
            if (std::abs(b - 1.35) < .81 && (!up() || std::abs(a) > 1.53))
                return true;
            return (std::abs(a) > 3.14 && (std::abs(b + 4.65) < 1.13 || std::abs(b - 4.35) < 1.13));
        };
        if (!solid(x + vx / Hz, y))
            x += vx / Hz;
        else
            vx = 0;
        if (!solid(x, y + vy / Hz))
            y += vy / Hz;
        else {
            if (!blocked && std::abs(y - 1.35) < .85) {
                event("gate.contact");
                blocked = true;
            }
            vy = 0;
        }
        roll += (vy + vx * .41) / Hz / .45;
        bool inside = std::hypot(x, y + 3.) < 1.16;
        if (inside && !plate && !up()) {
            open = tick;
            frames = 0;
            blocked = false;
            event("plate.enter");
            event("gate.open");
        }
        if (open == tick)
            through = false;
        if (up() && y > 2.12)
            through = true;
        plate = inside;
        if (y > 6.3 && std::abs(x) < 1.38) {
            finish = tick;
            event("finish");
        }
    }
};
} // namespace yard
