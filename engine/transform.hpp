#pragma once
#include "entities.hpp"
namespace view {
using World = std::map<string, Resolved>;
inline float length(V a) {
    return std::sqrt(dot(a, a));
}
inline V normal(V a) {
    float d = length(a);
    check(d > 1e-8f, "Degenerate axis");
    return a * (1 / d);
}
inline V axis(const Affine &m, int i) {
    return i == 0 ? m.x : i == 1 ? m.y : m.z;
}
inline V inverseVector(const Affine &m, V v) {
    auto yz = cross(m.y, m.z);
    float d = dot(m.x, yz);
    check(std::abs(d) > 1e-12f, "Singular parent transform");
    return V{dot(v, yz), dot(v, cross(m.z, m.x)), dot(v, cross(m.x, m.y))} * (1 / d);
}
inline V pivot(const vector<string> &ids, const World &w) {
    check(!ids.empty(), "Select an object first");
    V sum{};
    for (auto &id : ids)
        sum = sum + w.at(id).matrix.p;
    return sum * (1.f / ids.size());
}
inline float phase(const Entity &e, float time) {
    return e.turn ? float(std::fmod(double(time) * e.turn->degreesPerSecond, 360.0)) : 0;
}
// Convert a changed basis back to Rz * Ry * Rx. Only orthogonal columns can be
// represented by scene TRS, so reject shear instead of silently losing it.
inline void storeBasis(Entity &e, Affine m, float time) {
    V scale{length(m.x), length(m.y), length(m.z)};
    auto x = normal(m.x), y = normal(m.y), z = normal(m.z);
    check(std::max({std::abs(dot(x, y)), std::abs(dot(x, z)), std::abs(dot(y, z))}) < .0001f,
          "This edit would shear the object. Try Local scale, uniform scale, or edit its parent.");
    float cy = std::hypot(x.x, x.y);
    float ry = std::atan2(-x.z, cy), rx = cy > 1e-6f ? std::atan2(y.z, z.z) : 0,
          rz = cy > 1e-6f ? std::atan2(x.y, x.x) : std::atan2(-y.x, y.y);
    e.tr.rotation = {turn(rx / rad), turn(ry / rad - phase(e, time)), turn(rz / rad)};
    e.tr.scale = scale;
}
enum class Tool { Move, Rotate, Scale };
struct Change {
    Tool tool;
    bool local;
    int index;
    float amount, step;
    float delta() const {
        check(index >= 0 && (index < 3 || (index == 3 && tool == Tool::Scale)), "Invalid axis");
        check(step >= 0 && step <= 3600 && std::abs(amount) <= 3600, "Invalid snap or amount");
        float a = step > 0 ? std::round(amount / step) * step : amount;
        check(std::isfinite(a) && (tool != Tool::Scale || a > -1), "Scale factor must be positive");
        return a;
    }
    void apply(Scene &s) const {
        float a = delta();
        auto ids = s.roots();
        auto world = s.resolve();
        auto center = pivot(ids, world);
        if (a == 0)
            return;
        auto primary = world.at(ids.front()).matrix;
        V dir = normal(axis(local ? primary : Affine{}, index));
        float angle = rad * a;
        auto edit = [&](V v) {
            if (tool == Tool::Rotate)
                return v * std::cos(angle) + cross(dir, v) * std::sin(angle) +
                       dir * (dot(v, dir) * (1 - std::cos(angle)));
            if (index == 3)
                return v * (1 + a);
            return v + dir * (dot(v, dir) * a);
        };
        for (auto &id : ids) {
            auto &e = s.at(id);
            auto m = world.at(id).matrix;
            Affine parent = e.parent == "-" ? Affine{} : world.at(e.parent).matrix;
            auto inv = [&](V v) { return inverseVector(parent, v); };
            if (tool == Tool::Move) {
                e.tr.position = e.tr.position + inv(dir * a);
                continue;
            }
            if (ids.size() > 1)
                e.tr.position = inv(center + edit(m.p - center) - parent.p);
            if (tool == Tool::Scale && (local || index == 3)) {
                auto &v = e.tr.scale;
                if (index == 0 || index == 3)
                    v.x *= 1 + a;
                if (index == 1 || index == 3)
                    v.y *= 1 + a;
                if (index == 2 || index == 3)
                    v.z *= 1 + a;
            } else {
                storeBasis(e, {inv(edit(m.x)), inv(edit(m.y)), inv(edit(m.z))}, s.camera.time);
            }
        }
        s.resolve();
    }
};
inline void removeChosen(Scene &s) {
    std::set<string> gone;
    for (auto &id : s.roots())
        for (auto &n : s.order(id))
            gone.insert(n);
    check(!gone.empty(), "Empty selection");
    for (auto &id : gone)
        s.protectedIds.erase(id);
    std::erase_if(s.nodes, [&](auto &n) { return gone.contains(n.id); });
    s.select("-");
}
inline void copyChosen(Scene &s, const string &prefix, V offset) {
    auto ids = s.roots();
    auto w = s.resolve();
    check(!ids.empty() && validId(prefix), "Select objects and supply an ID");
    vector<string> fresh;
    for (auto &id : ids) {
        auto item = prefix + (ids.size() > 1 ? "." + std::to_string(fresh.size() + 1) : "");
        s.clone(id, item);
        auto &e = s.at(item);
        e.tr.position =
            e.tr.position + (e.parent == "-" ? offset : inverseVector(w.at(e.parent).matrix, offset));
        fresh.push_back(item);
    }
    s.select(fresh.front());
    s.secondary.assign(fresh.begin() + 1, fresh.end());
    s.resolve();
}
} // namespace view
