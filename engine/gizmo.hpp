#pragma once
#include "editor.hpp"
namespace view {
struct Tools {
    Tool tool = Tool::Move;
    bool selectOnly = true, local = false, snap = false;
    float step() const {
        return !snap ? 0 : tool == Tool::Move ? .5f : tool == Tool::Rotate ? 15.f : .1f;
    }
};
struct Grip {
    int index = -1;
    V direction{};
    float gain = 0;
};
struct Overlay {
    Projection cam;
    vector<Vertex> vertices;
    struct Segment {
        V a, b;
        Grip grip;
    };
    vector<Segment> segments;
    V center{};
    bool uniform = false;
    static constexpr uint32_t dark = 0x101924;
    void tri(V a, V b, V c, uint32_t color) {
        for (auto p : {a, b, c})
            vertices.push_back(
                {{2 * p.x / cam.width - 1, 2 * p.y / cam.height - 1, 0}, {}, Mesh::rgb(color), 0});
    }
    void line(V a, V b, float width, uint32_t color) {
        auto u = unit(V{a.y - b.y, b.x - a.x, 0}) * (width * .5f);
        tri(a - u, b - u, b + u, color);
        tri(b + u, a + u, a - u, color);
    }
    void square(V p, float r, uint32_t color) { line(p - X * r, p + X * r, r * 2, color); }
    void bracket(const Bounds &box, uint32_t color) {
        if (!box.valid)
            return;
        Bounds screen;
        for (int i = 0; i < 8; i++) {
            auto p = cam.project(box.corner(i));
            if (p.z < .075f)
                return;
            screen.include(p);
        }
        float l = screen.lo.x - 4, r = screen.hi.x + 4, t = screen.lo.y - 4, b = screen.hi.y + 4;
        float len = std::min({14.f, (r - l) * .33f, (b - t) * .33f});
        for (int i = 0; i < 4; i++) {
            V p{i & 1 ? r : l, i & 2 ? b : t, 0};
            for (auto edge : {X * (i & 1 ? -len : len), Y * (i & 2 ? -len : len)}) {
                line(p, p + edge, 4, dark);
                line(p, p + edge, 2, color);
            }
        }
    }
    Overlay(const Scene &s, int w, int h, const Tools &tools, int active = -1) : cam(s.camera, w, h) {
        if (s.selected == "-")
            return;
        auto world = s.resolve();
        auto ids = s.roots();
        auto boxes = geometry().boxes(s, world, false);
        for (auto &id : ids)
            bracket(boxes.at(id), id == ids.front() ? 0xffca65 : 0x65ffdf);
        if (tools.selectOnly)
            return;
        auto p = pivot(ids, world);
        center = cam.project(p);
        if (center.z < .1f)
            return;
        float metres = center.z / cam.focal;
        center.z = 0;
        auto basis = tools.local ? world.at(ids.front()).matrix : Affine{};
        const uint32_t colors[] = {0xff5966, 0x4ef3ae, 0x539aff};
        auto project = [&](V v) { return V{dot(v, cam.right), -dot(v, cam.up), 0}; };
        for (int i = 0; i < 3; i++) {
            auto a = normal(axis(basis, i));
            auto col = active == i ? 0xffcc54u : colors[i];
            if (tools.tool == Tool::Rotate) {
                auto u = normal(cross(a, std::abs(a.y) < .9f ? Y : Z)), v = cross(a, u);
                float radius = 58.f + i * 9;
                auto point = [&](int k) {
                    float angle = k * (2 * pi / 96);
                    return center + project(u * std::cos(angle) + v * std::sin(angle)) * radius;
                };
                for (int j = 0; j < 96; j++) {
                    auto start = point(j), end = point(j + 1);
                    if (length(end - start) < .2f)
                        continue;
                    line(start, end, 5, dark);
                    line(start, end, 2.7f, col);
                    segments.push_back({start, end, {i, unit(end - start), 1 / (radius * rad)}});
                }
            } else {
                V d = project(a);
                float f = length(d);
                if (f < .08f)
                    continue;
                d = d * (1 / f);
                auto side = V{-d.y, d.x, 0};
                auto tip = center + d * (54 + 40 * f), start = center + d * 11;
                line(start, tip, 6, dark);
                line(start, tip, 3, col);
                if (tools.tool == Tool::Move) {
                    tri(tip + d * 3, tip - d * 17 + side * 9, tip - d * 17 - side * 9, dark);
                    tri(tip, tip - d * 15 + side * 6, tip - d * 15 - side * 6, col);
                } else {
                    square(tip, 8, dark);
                    square(tip, 6, col);
                }
                segments.push_back({start, tip, {i, d, tools.tool == Tool::Scale ? .01f : metres / f}});
            }
        }
        uniform = tools.tool == Tool::Scale;
        square(center, uniform ? 9 : 5, dark);
        square(center, uniform ? 7 : 3, active == 3 ? 0xffcc54 : 0xffffff);
    }
    Grip hit(float x, float y) const {
        V p{x, y, 0};
        Grip best;
        if (uniform && std::abs(x - center.x) <= 10 && std::abs(y - center.y) <= 10)
            return {3, {0, -1, 0}, .01f};
        float distance = 9;
        for (auto &s : segments) {
            auto d = s.b - s.a;
            auto nearest = s.a + d * std::clamp(dot(p - s.a, d) / dot(d, d), 0.f, 1.f);
            float error = length(p - nearest);
            if (error < distance) {
                distance = error;
                best = s.grip;
            }
        }
        return best;
    }
};
// Previews always start at the mouse-down pose. Only release changes history.
struct Manipulation {
    Scene before;
    Grip grip;
    Tools tools;
    V start;
    string error;
    float value = 0;
    bool active() const { return grip.index >= 0; }
    void begin(const Scene &s, Grip g, Tools mode, float x, float y) {
        before = s;
        grip = g;
        tools = mode;
        start = {x, y, 0};
        error.clear();
        value = 0;
    }
    void preview(Editor &s, float x, float y) {
        if (!active())
            return;
        Change op{tools.tool, tools.local, grip.index,
                  dot(V{x, y, 0} - start, grip.direction) * grip.gain, tools.step()};
        try {
            auto next = before;
            value = op.delta();
            op.apply(next);
            s.commit(std::move(next), false);
            error.clear();
        } catch (const std::runtime_error &e) {
            error = e.what();
            s.commit(before, false);
        }
    }
    bool finish(Editor &s, bool accept) {
        if (!active())
            return false;
        grip = {};
        if (!accept || !error.empty()) {
            s.commit(before, false);
            return false;
        }
        if (before == s.current)
            return false;
        Editor::push(s.undo, before);
        s.redo.clear();
        return true;
    }
};
} // namespace view
