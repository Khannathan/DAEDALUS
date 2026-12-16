#pragma once
#include "scene.hpp"
#include "transform.hpp"
namespace view {
struct Projection {
    State camera;
    float width, height, focal;
    V eye, forward, right, up;
    Projection(const State &c, int w, int h)
        : camera(c), width(float(w)), height(float(h)),
          focal(height * .5f / std::tan(c.fov * rad * .5f)), eye(c.eye()), forward(c.direction()),
          right(c.right()), up(c.up()) {}
    V project(V p) const {
        auto v = p - eye;
        float z = dot(v, forward), f = focal / std::max(.075f, z);
        return {width * .5f + dot(v, right) * f, height * .5f - dot(v, up) * f, z};
    }
    V ray(float x, float y) const {
        return forward + right * ((x - width * .5f) / focal) + up * ((height * .5f - y) / focal);
    }
};
struct Bounds {
    V lo{}, hi{};
    bool valid = false;
    void include(V v) {
        if (!valid) {
            lo = hi = v;
            valid = true;
            return;
        }
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
    void merge(const Bounds &b) {
        if (b.valid) {
            include(b.lo);
            include(b.hi);
        }
    }
    V corner(int i) const { return {i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z}; }
};
// Same local mesh pivot and per-material animation as meridian.hlsl.
inline Affine posed(const Entity &e, const Resolved &r, float t) {
    if (e.shape != "rotor" && e.shape != "dials" && e.shape != "lens")
        return r.matrix;
    float a = t * r.speed;
    V rot = e.shape == "rotor" ? V{0, 0, a * .19f / rad} : V{0, a * .36f / rad, 0};
    return r.matrix.child({{}, rot});
}
struct Geometry {
    Mesh mesh;
    std::map<string, Bounds> local;
    Geometry() {
        for (auto &[id, s] : mesh.sections)
            for (unsigned i = 0; i < s.count; i++)
                local[id].include(mesh.v[s.start + i].pos - s.pivot);
    }
    std::map<string, Bounds> boxes(const Scene &s, const World &w, bool exact) const {
        std::map<string, Bounds> boxes;
        for (auto &e : s.nodes) {
            auto &b = boxes[e.id];
            if (e.shape == "group" || !w.at(e.id).visible)
                continue;
            auto m = posed(e, w.at(e.id), s.camera.time);
            if (exact) {
                auto part = mesh.sections.at(e.shape);
                for (unsigned i = 0; i < part.count; i++)
                    b.include(m.point(mesh.v[part.start + i].pos - part.pivot));
            } else {
                auto &box = local.at(e.shape);
                for (int i = 0; i < 8; i++)
                    b.include(m.point(box.corner(i)));
            }
        }
        auto lookup = s.index();
        auto order = s.order();
        for (auto it = order.rbegin(); it != order.rend(); ++it) {
            auto &p = lookup.at(*it)->parent;
            if (p != "-")
                boxes[p].merge(boxes.at(*it));
        }
        return boxes;
    }
    string pick(const Scene &s, int width, int height, float x, float y) const {
        check(width >= 1 && height >= 1 && width <= 32768 && height <= 32768 && x >= 0 && x < width &&
                  y >= 0 && y < height,
              "Pick outside viewport");
        Projection cam(s.camera, width, height);
        auto d = cam.ray(x + .5f, y + .5f);
        auto w = s.resolve();
        float nearest = 250;
        string hit = "-";
        auto lookup = s.index();
        for (auto &id : s.order()) {
            auto &e = *lookup.at(id);
            auto &r = w.at(id);
            if (!r.visible || e.shape == "group")
                continue;
            auto m = posed(e, r, s.camera.time);
            auto part = mesh.sections.at(e.shape);
            V ray = inverseVector(m, d), origin = inverseVector(m, cam.eye - m.p) + part.pivot;
            for (unsigned i = part.start; i < part.start + part.count; i += 3) {
                V a = mesh.v[i].pos, b = mesh.v[i + 1].pos - a, c = mesh.v[i + 2].pos - a;
                V h = cross(ray, c);
                float det = dot(b, h);
                if (std::abs(det) < 1e-15f)
                    continue;
                V t = origin - a;
                float u = dot(t, h) / det;
                if (u < 0 || u > 1)
                    continue;
                V q = cross(t, b);
                float v = dot(ray, q) / det;
                if (v < 0 || u + v > 1)
                    continue;
                float z = dot(c, q) / det;
                if (z >= .075f && z <= nearest && !(cam.eye.y > -7.5f && cam.eye.y + z * d.y < -7.5f)) {
                    hit = id;
                    nearest = z;
                }
            }
        }
        return hit;
    }
    string report(const Scene &s) const {
        auto boxesById = boxes(s, s.resolve(), true);
        string out = "{\"version\":1,\"revision\":" + escaped(s.fingerprint()) + ",\"selection\":[";
        for (auto &id : s.selection()) {
            if (out.back() != '[')
                out += ',';
            out += escaped(id);
        }
        out += "],\"bounds\":{";
        for (auto &[id, b] : boxesById) {
            if (out.back() != '{')
                out += ',';
            out += "\n" + escaped(id) + ":";
            out += b.valid ? "{\"min\":" + jsonVec(b.lo) + ",\"max\":" + jsonVec(b.hi) + "}" : "null";
        }
        return out + "\n}}\n";
    }
};
inline const Geometry &geometry() {
    static const Geometry value;
    return value;
}
} // namespace view
