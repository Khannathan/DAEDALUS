#pragma once
#include "director.hpp"
namespace view::director {
inline Evidence capture(const Scene &s, const fs::path &d) {
    Renderer r;
    r.open(geometry().mesh);
    r.resize(800, 450);
    r.setScene(s);
    r.render(s.camera, true);
    using Clock = std::chrono::steady_clock;
    auto start = Clock::now();
    Pixels pixels;
    for (int i = 0; i < 3; ++i)
        pixels = r.render(s.camera, true);
    auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count() / 3;
    save(d, s, r, pixels);
    std::ostringstream stats;
    stats << s.nodes.size() << " entities / " << r.vertexCount / 3 << " triangles / " << std::fixed
          << std::setprecision(2) << ms << " ms incl. readback (800x450)";
    store(d / "performance.txt", stats.str());
    return {stats.str(), std::move(pixels)};
}
} // namespace view::director
