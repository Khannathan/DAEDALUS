#pragma once
#include "editor.hpp"
namespace view {
inline const string spatialGuide =
    "World construction using selected roots. selection.linear PREFIX NEW_COPIES DX DY DZ; "
    "selection.radial PREFIX NEW_COPIES AXIS CENTER_X CENTER_Y CENTER_Z STEP_DEGREES; "
    "selection.mirror PREFIX AXIS PLANE (mirror layout, preserves mesh handedness); "
    "selection.align AXIS min|center|max to first root; selection.distribute AXIS (3+ roots); "
    "selection.surface TARGET_ID GAP (drop bounds bottom to mesh under centre). AXIS x/y/z. "
    "Copies start at step 1 and become selected. IDs prefix.1 etc, prefix.1.1 for multiple roots, "
    ".oldID for descendants.\n";
inline const string queryGuide =
    "Optional private trial: instead of a final patch you may request a survey. Start DQUERY 1 then "
    "scene.require REVISION, "
    "optional entity/selection edits on the original copy, then one or more probe lines, then "
    "scene.end. One command per line. "
    "probe.distance ID ID (pivots, bounds gap, alignment); probe.ray X Y Z X2 Y2 Z2 (first visible mesh "
    "hit); "
    "probe.sight X Y Z TARGET_ID (ray toward target bounds center, excluding its subtree); "
    "probe.grid TARGET_ID X Y Z DX DZ NX NZ (sample origins on XZ, row-major, up to 1024 rays per "
    "survey); "
    "probe.width X Y Z x|z HALF_SPAN (clear width from center at this height); probe.bounds ID; "
    "probe.audit. "
    "probe.passage X Y Z x|z HALF_SPAN STEP_FORWARD STATIONS STEP_Y HEIGHTS (smallest width across a "
    "route, forward along the other horizontal axis). "
    "Trial edits are discarded. Restate all desired changes in final DPATCH. Bounds warnings are "
    "advisory.\n";
inline string queryLine(const Survey &q, const string &line, int &rays) {
    Arguments a(line);
    auto op = a.word();
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(7) << "{\"op\":" << escaped(op);
    auto budget = [&](int n) { check((rays += n) <= 1024, "Limit of 1024 survey rays exceeded"); };
    auto position = [&]() {
        auto v = a.xyz();
        check(length(v) <= 1500, "Survey position out of range");
        return v;
    };
    if (op == "probe.distance") {
        auto id = a.word(), other = a.word();
        auto gap = gapVector(q.box(id), q.box(other));
        auto delta = q.world.at(other).matrix.p - q.world.at(id).matrix.p;
        out << ",\"pivots\":" << length(delta) << ",\"delta\":" << jsonVec(delta)
            << ",\"aabbGap\":" << separation(gap) << ",\"signedAxisGaps\":" << jsonVec(gap)
            << ",\"boundsOverlap\":" << (intersects(gap) ? "true" : "false");
    } else if (op == "probe.bounds") {
        auto &b = q.box(a.word());
        out << ",\"min\":" << jsonVec(b.lo) << ",\"max\":" << jsonVec(b.hi);
    } else if (op == "probe.ray" || op == "probe.sight") {
        budget(1);
        auto pos = position();
        string ignore;
        V end{};
        if (op == "probe.sight") {
            ignore = a.word();
            end = middle(q.box(ignore));
        } else
            end = position();
        auto hit = q.cast(pos, end, ignore);
        out << ",\"firstBlocker\":" << (hit.id.empty() ? "null" : escaped(hit.id))
            << ",\"distance\":" << hit.distance
            << ",\"point\":" << jsonVec(pos + normal(end - pos) * hit.distance);
    } else if (op == "probe.width" || op == "probe.passage") {
        auto pos = position();
        auto i = dimensionIndex(a.word());
        float span = a.number();
        check(i != 1 && span > .001f && span <= 500, "Expected horizontal axis and half-span up to 500");
        float forward = 0, rise = 0;
        int steps = 1, heights = 1;
        if (op == "probe.passage") {
            forward = a.number();
            steps = whole(a.number(), 512);
            rise = a.number();
            heights = whole(a.number(), 512);
            check(std::abs(forward) * steps <= 1500 && std::abs(rise) * heights <= 1500,
                  "Passage out of range");
        }
        budget(2 * steps * heights);
        auto d = axis(Affine{}, i) * span;
        float minimum = 2 * span + 1;
        V at{};
        Contact left{}, right{};
        int capped = 0;
        for (int j = 0; j < steps; j++)
            for (int h = 0; h < heights; h++) {
                auto point = pos + axis(Affine{}, 2 - i) * (forward * j) + Y * (rise * h);
                auto l = q.cast(point, point - d), r = q.cast(point, point + d);
                if (l.id.empty() || r.id.empty())
                    ++capped;
                if (l.distance + r.distance < minimum) {
                    minimum = l.distance + r.distance;
                    left = l;
                    right = r;
                    at = point;
                }
            }
        out << ",\"width\":" << minimum << ",\"at\":" << jsonVec(at)
            << ",\"samples\":" << steps * heights << ",\"cappedSamples\":" << capped
            << ",\"negativeHit\":" << escaped(left.id) << ",\"positiveHit\":" << escaped(right.id)
            << ",\"capped\":" << (left.id.empty() || right.id.empty() ? "true" : "false");
    } else if (op == "probe.grid") {
        auto target = a.word();
        auto end = middle(q.box(target));
        auto start = position();
        float dx = a.number(), dz = a.number();
        int nx = whole(a.number(), 1024), nz = whole(a.number(), 1024);
        budget(nx * nz);
        check(std::abs(dx) <= 500 && std::abs(dz) <= 500, "Grid spacing exceeds limits");
        int visible = 0;
        std::map<string, int> blockers;
        out << ",\"rows\":[";
        for (int z = 0; z < nz; z++) {
            string row;
            for (int x = 0; x < nx; x++) {
                auto p = start + V{dx * x, 0, dz * z};
                auto hit = q.cast(p, end, target);
                if (hit.id.empty()) {
                    ++visible;
                    row += '1';
                } else {
                    blockers[hit.id]++;
                    row += '0';
                }
            }
            out << (z ? "," : "") << escaped(row);
        }
        out << "],\"clear\":" << visible << ",\"samples\":" << nx * nz << ",\"blockers\":{";
        bool first = true;
        for (auto &[id, n] : blockers) {
            out << (first ? "" : ",") << escaped(id) << ":" << n;
            first = false;
        }
        out << "}";
    } else if (op == "probe.audit")
        out << ",\"audit\":" << q.report();
    else
        throw std::runtime_error("Unknown probe");
    a.finish();
    return out.str() + "}";
}
inline string queryScene(const Scene &base, const string &protocol, bool allowEdits = true) {
    check(protocol.size() <= 131072, "Oversize survey");
    std::istringstream file(protocol);
    string line, commands = "DPATCH 1\nscene.require " + base.fingerprint() + "\n";
    vector<string> queries;
    int count = 0;
    bool end = false;
    while (std::getline(file, line)) {
        if (line.ends_with('\r'))
            line.pop_back();
        if (line.empty() || line.starts_with('#'))
            continue;
        check(!end && ++count <= 323 && line.size() <= 768 &&
                  std::all_of(line.begin(), line.end(),
                              [](unsigned char c) { return c >= 32 && c <= 126; }),
              "Bad survey line or budget");
        if (count == 1)
            check(line == "DQUERY 1", "Expected DQUERY 1");
        else if (count == 2)
            check(line == "scene.require " + base.fingerprint(), "Missing or stale survey revision");
        else if (line == "scene.end")
            end = true;
        else if (line.starts_with("probe."))
            queries.push_back(line);
        else {
            check(allowEdits && queries.empty() && count <= 258 &&
                      (line.starts_with("entity.") || line.starts_with("selection.")) &&
                      !line.starts_with("selection.pick") && !line.starts_with("entity.frame"),
                  "Invalid trial operation");
            commands += line + "\n";
        }
    }
    check(end && !queries.empty() && queries.size() <= 64, "Expected 1..64 probes then scene.end");
    auto trial = parseScene(commands + "scene.end\n", base, true);
    Survey q(trial);
    string out = "{\"base\":" + escaped(base.fingerprint()) +
                 ",\"trial\":" + escaped(trial.fingerprint()) +
                 ",\"time\":" + std::to_string(trial.camera.time) + ",\"results\":[";
    int rays = 0;
    for (auto &entry : queries) {
        if (out.back() != '[')
            out += ",";
        out += queryLine(q, entry, rays);
        check(out.size() <= 131072, "Survey output too large. Request fewer probes.");
    }
    return out + "]}\n";
}
} // namespace view
