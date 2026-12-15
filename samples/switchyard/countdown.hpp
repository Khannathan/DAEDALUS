#pragma once
#include "simulation.hpp"

namespace yard {
enum class Band { empty, red, amber, mint };
struct Countdown {
    static constexpr int width = 170;
    int ticks, pixels;
    Band band;
};
inline Countdown countdown(const World &world) {
    const int t = world.up() ? std::clamp(duration - (world.tick - world.open), 0, duration) : 0;
    const int pixels = (t * Countdown::width + duration / 2) / duration;
    return {t, t ? std::max(1, pixels) : 0,
            !t                  ? Band::empty
            : t * 2 > duration  ? Band::mint
            : t * 4 >= duration ? Band::amber
                                : Band::red};
}
inline bool closingSoon(const World &a) {
    const int remaining = countdown(a).ticks;
    return !a.through && remaining > 0 && remaining <= Hz;
}
} // namespace yard
