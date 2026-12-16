#pragma once
#include "cameras.hpp"
namespace view::director {
inline Pixels sheet(Renderer &r, const Scene &s, const Views &views, const Pixels &first = {}) {
    r.setScene(s);
    Pixels page(1600 * 900 * 4);
    for (int i = 0; i < 4; i++) {
        auto frame = i == 0 && !first.empty() ? first : r.render(views.poses[i], true);
        check(frame.size() == 800 * 450 * 4, "Missing survey frame");
        for (int y = 0; y < 450; y++)
            std::copy_n(frame.begin() + y * 3200, 3200,
                        page.begin() + ((y + (i / 2) * 450) * 1600 + (i % 2) * 800) * 4);
    }
    return page;
}
inline Evidence capture(const Scene &s, const fs::path &d, const Scene *base) {
    Renderer r;
    r.open(geometry().mesh);
    r.resize(800, 450);
    r.setScene(s);
    vector<double> draw, copy;
    Evidence ev;
    std::ostringstream samples;
    samples.imbue(std::locale::classic());
    samples << "sample,render_ms,readback_ms\n";
    for (int i = -2; i < 9; ++i) {
        Renderer::Timing t;
        ev.pixels = r.render(s.camera, true, {}, &t);
        if (i < 0)
            continue;
        draw.push_back(t.drawMs);
        copy.push_back(t.copyMs);
        samples << i + 1 << "," << t.drawMs << "," << t.copyMs << "\n";
    }
    save(d, s, r, ev.pixels);
    store(d / "timings.csv", samples.str());
    std::ostringstream stats;
    stats.imbue(std::locale::classic());
    stats << s.nodes.size() << " entities / " << r.vertexCount / 3 << " triangles / " << std::fixed
          << std::setprecision(2) << "render " << percentile(draw, .5) << " / " << percentile(draw, .95)
          << " ms, readback " << percentile(copy, .5) << " / " << percentile(copy, .95)
          << " ms (median / p95, 800x450)";
    ev.stats = stats.str();
    store(d / "performance.txt",
          ev.stats + "\nTwo warm-ups, nine measured frames, synchronized wall time per phase.\n");
    ev.audit = Survey(s).report();
    store(d / "survey.json", ev.audit);
    Views views(s, base);
    ev.views = "Views (row order)";
    for (int i = 0; i < 4; i++) {
        ev.views += " / " + views.titles[i];
        store(d / ("camera-" + std::to_string(i + 1) + ".dview"), views.poses[i].encode());
    }
    ev.sheet = sheet(r, s, views, ev.pixels);
    writeBitmap(d / "views.bmp", 1600, 900, ev.sheet);
    if (base) {
        ev.matched = sheet(r, *base, views);
        writeBitmap(d / "original-matched.bmp", 1600, 900, ev.matched);
    }
    return ev;
}
} // namespace view::director
