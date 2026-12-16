#pragma once
#include "spatial.hpp"
namespace view {
inline float coord(V v, int i) {
    return i == 0 ? v.x : i == 1 ? v.y : v.z;
}
inline int dimensionIndex(const string &a) {
    check(a == "x" || a == "y" || a == "z", "Expected world axis x, y or z");
    return a == "x" ? 0 : a == "y" ? 1 : 2;
}
inline V middle(const Bounds &b) {
    check(b.valid, "No visible geometry in bounds");
    return (b.lo + b.hi) * .5f;
}
inline V gapVector(const Bounds &a, const Bounds &b) {
    check(a.valid && b.valid, "Need two visible objects");
    auto gap = [&](int i) { return std::max(coord(a.lo - b.hi, i), coord(b.lo - a.hi, i)); };
    return {gap(0), gap(1), gap(2)};
}
inline float separation(V g) {
    auto d = V{std::max(0.f, g.x), std::max(0.f, g.y), std::max(0.f, g.z)};
    return length(d);
}
inline bool intersects(V g) {
    return std::max({g.x, g.y, g.z}) < -.001f;
}
struct Contact {
    string id;
    float distance;
};
struct Survey {
    const Scene &s;
    World world;
    std::map<string, Bounds> boxes, parts;
    struct Item {
        const Entity *e;
        Affine pose;
        Bounds box;
        Section section;
    };
    vector<Item> items;
    mutable uint64_t remaining = 80000000;
    explicit Survey(const Scene &scene) : s(scene), world(s.resolve()) {
        const auto &mesh = geometry().mesh;
        for (auto &e : s.nodes) {
            auto &w = world.at(e.id);
            Bounds &b = parts[e.id];
            if (!w.visible || e.shape == "group")
                continue;
            auto m = posed(e, w, s.camera.time);
            auto section = mesh.sections.at(e.shape);
            for (unsigned i = 0; i < section.count; i++)
                b.include(m.point(mesh.v[section.start + i].pos - section.pivot));
            items.push_back({&e, m, b, section});
        }
        boxes = parts;
        auto lookup = s.index();
        auto order = s.order();
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            auto parent = lookup.at(*it)->parent;
            if (parent != "-")
                boxes[parent].merge(boxes.at(*it));
        }
    }
    const Bounds &box(const string &id) const {
        check(boxes.contains(id) && boxes.at(id).valid, "No visible bounds for " + id);
        return boxes.at(id);
    }
    static bool crosses(Bounds b, V start, V direction, float limit) {
        float enter = 0, exit = limit;
        for (int i = 0; i < 3; i++) {
            float d = coord(direction, i), lo = coord(b.lo - start, i) - .0001f,
                  hi = coord(b.hi - start, i) + .0001f;
            if (std::abs(d) < 1e-9f) {
                if (lo > 0 || hi < 0)
                    return false;
                continue;
            }
            lo /= d;
            hi /= d;
            enter = std::max(enter, std::min(lo, hi));
            exit = std::min(exit, std::max(lo, hi));
            if (exit < enter)
                return false;
        }
        return true;
    }
    // Transform each segment to mesh space. Keep ray magnitude so t remains in metres.
    Contact cast(V start, V end, const string &ignore = "", const string &only = "") const {
        auto extent = length(end - start);
        check(std::isfinite(extent) && extent > .001f && extent <= 4000,
              "Segment outside 0.001..4000 metres");
        V dir = normal(end - start);
        Contact hit{"", extent};
        auto &mesh = geometry().mesh;
        for (auto &item : items) {
            auto &id = item.e->id;
            if (!crosses(item.box, start, dir, hit.distance))
                continue;
            if ((!ignore.empty() && s.below(id, ignore)) || (!only.empty() && !s.below(id, only)))
                continue;
            auto &sec = item.section;
            check(remaining >= sec.count / 3,
                  "Triangle budget exceeded. Split the survey or reduce samples.");
            remaining -= sec.count / 3;
            V ray = inverseVector(item.pose, dir),
              o = inverseVector(item.pose, start - item.pose.p) + sec.pivot;
            for (unsigned i = sec.start; i < sec.start + sec.count; i += 3) {
                V a = mesh.v[i].pos, b = mesh.v[i + 1].pos - a, c = mesh.v[i + 2].pos - a;
                auto h = cross(ray, c);
                float det = dot(b, h);
                if (std::abs(det) < 1e-15f)
                    continue;
                auto t = o - a;
                float u = dot(t, h) / det;
                if (u < 0 || u > 1)
                    continue;
                auto q = cross(t, b);
                float v = dot(ray, q) / det;
                if (v < 0 || u + v > 1)
                    continue;
                float z = dot(c, q) / det;
                if (z > .0001f && z < hit.distance)
                    hit = {id, z};
            }
        }
        return hit;
    }
    string report() const {
        std::ostringstream out;
        out.imbue(std::locale::classic());
        out << "{\"revision\":" << escaped(s.fingerprint()) << ",\"time\":" << s.camera.time
            << ",\"method\":\"visible mesh world AABBs, support tolerance 0.03 m, heuristic "
               "only\",\"overlaps\":[";
        size_t pairs = 0, isolated = 0;
        std::set<string> connected;
        for (size_t i = 0; i < items.size(); i++) {
            auto &a = items[i];
            for (size_t j = i + 1; j < items.size(); j++) {
                auto &b = items[j];
                auto g = gapVector(a.box, b.box);
                if (separation(g) <= .03f) {
                    connected.insert(a.e->id);
                    connected.insert(b.e->id);
                }
                if (intersects(g)) {
                    if (pairs < 256)
                        out << (pairs ? "," : "") << "[" << escaped(a.e->id) << "," << escaped(b.e->id)
                            << "]";
                    ++pairs;
                }
            }
        }
        out << "],\"overlapCount\":" << pairs << ",\"isolatedAboveWater\":[";
        for (auto &item : items)
            if (item.box.lo.y > -7.47f && !connected.contains(item.e->id)) {
                out << (isolated++ ? "," : "") << escaped(item.e->id);
            }
        out << "],\"isolatedCount\":" << isolated << "}\n";
        return out.str();
    }
};
} // namespace view
