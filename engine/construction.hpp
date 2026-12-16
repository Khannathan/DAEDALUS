#pragma once
#include "survey.hpp"
namespace view {
inline int whole(float n, int limit) {
    check(n >= 1 && n <= limit && n == std::floor(n),
          "Expected positive integer no greater than " + std::to_string(limit));
    return int(n);
}
inline void shiftWorld(Scene &s, const World &w, const string &id, V delta) {
    auto &e = s.at(id);
    e.tr.position =
        e.tr.position + (e.parent == "-" ? delta : inverseVector(w.at(e.parent).matrix, delta));
}
// Clone selected hierarchies in one transaction. Reflections preserve handedness by
// reversing the local X basis, including child offsets, on the new assemblies.
template <class Args> void buildSelection(Scene &s, const string &op, Args &a) {
    auto ids = s.roots();
    check(!ids.empty(), "Select a source assembly first");
    if (op == "selection.linear" || op == "selection.radial" || op == "selection.mirror") {
        auto prefix = a.word();
        bool mirror = op == "selection.mirror", linear = op == "selection.linear";
        int count = mirror ? 1 : whole(a.number(), 2047);
        V step{}, center{}, dir{};
        float angle = 0;
        if (linear)
            step = a.xyz();
        else {
            dir = axis(Affine{}, dimensionIndex(a.word()));
            if (mirror)
                center = dir * a.number();
            else {
                center = a.xyz();
                angle = a.number();
            }
        }
        check(validId(prefix) && std::abs(angle) <= 3600, "Invalid copy ID or angle");
        auto w = s.resolve();
        vector<vector<string>> groups;
        size_t size = 0;
        for (auto &id : ids) {
            groups.push_back(s.order(id));
            size += groups.back().size();
        }
        check(size * count + s.nodes.size() <= entityLimit, "Array exceeds 2048 entities");
        auto original = s.nodes;
        std::map<string, const Entity *> src;
        std::set<string> used;
        for (auto &e : original) {
            src[e.id] = &e;
            used.insert(e.id);
        }
        vector<string> fresh;
        for (int n = 1; n <= count; n++) {
            auto transform = [&](V v) {
                if (linear)
                    return v;
                if (mirror)
                    return v - dir * (2 * dot(v, dir));
                float t = rad * angle * n;
                return v * std::cos(t) + cross(dir, v) * std::sin(t) +
                       dir * (dot(v, dir) * (1 - std::cos(t)));
            };
            for (size_t k = 0; k < ids.size(); k++) {
                auto &source = ids[k];
                auto name = prefix + "." + std::to_string(n) +
                            (ids.size() > 1 ? "." + std::to_string(k + 1) : "");
                fresh.push_back(name);
                auto mapped = [&](const string &id) { return id == source ? name : name + "." + id; };
                for (auto &id : groups[k]) {
                    auto e = *src.at(id);
                    e.id = mapped(id);
                    check(validId(e.id) && used.insert(e.id).second,
                          "Duplicate or long copy ID " + e.id);
                    if (id == source) {
                        auto m = w.at(id).matrix;
                        auto parent = e.parent == "-" ? Affine{} : w.at(e.parent).matrix;
                        auto local = [&](V v) { return inverseVector(parent, transform(v)); };
                        e.tr.position = inverseVector(parent, center + transform(m.p - center) +
                                                                  step * float(n) - parent.p);
                        if (!linear) {
                            if (mirror && e.turn)
                                e.turn->degreesPerSecond *= -1;
                            storeBasis(e, {local(m.x) * (mirror ? -1.f : 1.f), local(m.y), local(m.z)},
                                       s.camera.time);
                        }
                        e.name = e.name.substr(0, 40) + " " + std::to_string(n);
                    } else {
                        e.parent = mapped(e.parent);
                        if (mirror) {
                            e.tr.position.x *= -1;
                            e.tr.rotation.y *= -1;
                            e.tr.rotation.z *= -1;
                            if (e.turn)
                                e.turn->degreesPerSecond *= -1;
                        }
                    }
                    s.nodes.push_back(std::move(e));
                }
            }
        }
        s.select(fresh.front());
        s.secondary.assign(fresh.begin() + 1, fresh.end());
        return;
    }
    Survey survey(s);
    if (op == "selection.surface") {
        auto target = a.word();
        float gap = a.number();
        survey.box(target);
        check(std::abs(gap) <= 100, "Excessive gap");
        for (auto &id : ids) {
            check(!s.below(id, target) && !s.below(target, id), "Choose an independent surface");
            auto &b = survey.box(id);
            auto point = middle(b);
            point.y = b.lo.y + .001f;
            auto hit = survey.cast(point, point - Y * 1500, "", target);
            check(!hit.id.empty(), "No surface below " + id);
            shiftWorld(s, survey.world, id, Y * (gap + .001f - hit.distance));
        }
        return;
    }
    bool align = op == "selection.align";
    check(align || op == "selection.distribute", "Unknown construction operation");
    check(ids.size() >= (align ? 2 : 3), "Select two roots for align or three for distribution");
    int i = dimensionIndex(a.word());
    string edge = align ? a.word() : "center";
    check(edge == "min" || edge == "max" || edge == "center", "Use min, center or max");
    auto pos = [&](const string &id) {
        auto &b = survey.box(id);
        return coord(edge == "min" ? b.lo : edge == "max" ? b.hi : middle(b), i);
    };
    if (!align)
        std::stable_sort(ids.begin(), ids.end(), [&](auto &l, auto &r) { return pos(l) < pos(r); });
    float first = pos(ids.front()), last = pos(ids.back());
    for (size_t j = 1; j < ids.size() - (align ? 0 : 1); j++) {
        float target = align ? first : first + (last - first) * j / (ids.size() - 1);
        shiftWorld(s, survey.world, ids[j], axis(Affine{}, i) * (target - pos(ids[j])));
    }
}
} // namespace view
