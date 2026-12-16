#pragma once
#include "entities.hpp"
namespace view {
// Values are stored in display RGB. The shader performs lighting in linear space.
enum Kind { Metal, Glass, Lamp, Terrain, Sky, Rotor, Beacon, Heart, Dial, Filament, Stone, Deck };
struct Vertex {
    V pos, n;
    uint32_t rgb;
    float kind;
};
static_assert(sizeof(Vertex) == 32);
constexpr V X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1}, hub{0, 4.75f, 0};
constexpr uint32_t ice = 0x7afff7, ink = 0x263341, carbon = 0x151f2a, steel = 0x596775, ivory = 0xdedccb,
                   brass = 0xdb7731, gold = 0xffac46, snow = 0xe9eff8;
struct Section {
    uint32_t start, count;
    V pivot;
    bool shadow;
};
struct Instance {
    V x;
    float tx;
    V y;
    float ty;
    V z;
    float tz;
    V color;
    float spin;
};
static_assert(sizeof(Instance) == 64);
struct Draw {
    Section part;
    Instance instance;
};
struct Mesh {
    std::map<string, Section> sections;
    uint32_t cursor = 0;
    void mark(const string &name, V pivot = {}, bool shadow = true) {
        sections[name] = {cursor, uint32_t(v.size()) - cursor, pivot, shadow};
        cursor = uint32_t(v.size());
    }
    static vector<Draw> assemble(const Scene &s, const std::map<string, Section> &parts) {
        auto world = s.resolve();
        vector<Draw> items;
        auto lookup = s.index();
        for (auto &id : s.order()) {
            auto &e = *lookup.at(id);
            auto &w = world.at(id);
            if (!w.visible || e.shape == "group")
                continue;
            auto part = parts.at(e.shape);
            auto &m = w.matrix;
            V d = m.p - m.direction(part.pivot);
            V tint = w.lamps == "amber"    ? V{1, .47f, .055f}
                     : w.lamps == "mint"   ? V{.08f, 1, .73f}
                     : w.lamps == "violet" ? V{.7f, .28f, 1}
                     : w.lamps == "red"    ? V{1, .06f, .02f}
                     : w.lamps == "off"    ? V{}
                                           : V{-1, -1, -1};
            items.push_back({part, {m.x, d.x, m.y, d.y, m.z, d.z, tint, w.speed}});
        }
        items.push_back({parts.at("sky"), {{1, 0, 0}, 0, {0, 1, 0}, 0, {0, 0, 1}, 0, {-1, -1, -1}, 1}});
        return items;
    }

    vector<Vertex> v;
    uint32_t shadowCount = 0, skyStart = 0;
    static uint32_t rgb(uint32_t col, float k = 1) {
        auto c = [=](int i) { return uint32_t(std::clamp(float((col >> i) & 255) * k, 0.f, 255.f)); };
        return c(16) | (c(8) << 8) | (c(0) << 16) | 0xff000000u;
    }
    void triangle(V a, V b, V c, uint32_t col, int kind = Metal) {
        V n = unit(cross(b - a, c - a));
        auto color = rgb(col);
        for (auto p : {a, b, c})
            v.push_back({p, n, color, float(kind)});
    }
    void quad(V a, V b, V c, V d, uint32_t col, int k = Metal) {
        triangle(a, b, c, col, k);
        triangle(a, c, d, col, k);
    }
    void block(V o, V x, V y, V z, uint32_t col, int k = Metal) {
        auto pair = [&](V a, V b, V c) {
            quad(o + c - a - b, o + c + a - b, o + c + a + b, o + c - a + b, col, k);
            quad(o - c - a - b, o - c - a + b, o - c + a + b, o - c + a - b, col, k);
        };
        pair(x, y, z);
        pair(y, z, x);
        pair(z, x, y);
    }
    void box(V o, V size, uint32_t col, int k = Metal) {
        block(o, X * (size.x * .5f), Y * (size.y * .5f), Z * (size.z * .5f), col, k);
    }
    void beam(V a, V b, float w, uint32_t col, int k = Metal) {
        auto z = (b - a) * .5f, dx = unit(cross(std::abs(unit(z).y) > .96f ? X : Y, z)),
             dy = unit(cross(z, dx));
        block((a + b) * .5f, dx * w, dy * w, z, col, k);
    }
    // Annular extrusions including the two caps for broken arcs.
    void arc(V o, V u, V w, float inner, float outer, float halfDepth, float start, float sweep,
             int steps, uint32_t col, int k = Metal) {
        auto d = unit(cross(u, w)) * halfDepth;
        auto radial = [&](float a) { return u * std::cos(a) + w * std::sin(a); };
        V a = radial(start);
        for (int i = 0; i < steps; i++) {
            auto b = radial(start + sweep * (i + 1) / steps);
            V l = o + a * inner, h = o + a * outer, r = o + b * inner, t = o + b * outer;
            quad(l + d, h + d, t + d, r + d, col, k);
            quad(l - d, r - d, t - d, h - d, col, k);
            quad(h - d, t - d, t + d, h + d, col, k);
            quad(r - d, l - d, l + d, r + d, col, k);
            if (!i && sweep < 6.28f)
                quad(l - d, h - d, h + d, l + d, col, k);
            if (i == steps - 1 && sweep < 6.28f)
                quad(r - d, r + d, t + d, t - d, col, k);
            a = b;
        }
    }
    void disk(V o, float r, float height, uint32_t col, int k = Metal) {
        arc(o, X, Z, 0, r, height * .5f, 0, 2 * pi, 80, col, k);
    }
    void base() {
        disk({0, -4.9f, 0}, 5.4f, 9, ink);
        disk({0, -.46f, 0}, 6.28f, .65f, carbon);
        disk({0, -.125f, 0}, 6.13f, .24f, steel, Deck);
        disk({0, .01f, 0}, 4.76f, .04f, ink, Deck);
        for (int i = 0; i < 40; i++) {
            float a = i * 2 * pi / 40;
            V n = X * std::cos(a) + Z * std::sin(a), t = cross(Y, n);
            arc({0, 0, 0}, X, Z, 4.82f, 6.12f, .03f, a, .149f, 4, steel);
            arc({0, .04f, 0}, X, Z, 5.78f, 5.81f, .007f, a, .144f, 4, gold);
            arc({0, -.39f, 0}, X, Z, 6.26f, 6.295f, .034f, a, .131f, 4, i % 5 == 0 ? gold : ice, Lamp);
            block(n * 5.45f - Y * 3, t * .33f, Y * 2.35f, n * .5f, i % 5 ? steel : brass);
            if (std::abs(n.z) < .78f) {
                block(n * 6 + Y * .51f, t * .05f, Y * .48f, n * .048f, ink);
                for (float y : {.55f, 1.f})
                    block(n * 6 + Y * y, t * .49f, Y * .024f, n * .024f, y < .9f ? steel : gold);
            }
        }
        for (float r : {1.3f, 2.2f, 3.7f, 4.5f})
            arc({0, .044f, 0}, X, Z, r, r + .035f, .007f, 0, 2 * pi, 96, r < 3 ? ice : ivory,
                r < 3 ? Lamp : Metal);
        for (int side : {-1, 1}) {
            float x = side * 3.68f;
            box({x, .31f, 0}, {1.9f, .56f, 2.65f}, carbon);
            box({x, .65f, 0}, {1.64f, .19f, 2.41f}, brass);
            box({x, 1.13f, 0}, {1.58f, .8f, 2.1f}, steel);
            for (float z : {-.9f, .9f}) {
                beam({x + side * .43f, .65f, z}, {x - side * .1f, 2.59f, z * .70f}, .22f, ivory);
                box({x, .91f, z * 1.19f}, {.98f, .062f, .049f}, ice, Lamp);
            }
            for (int i = 0; i < 7; i++)
                box({x - .39f + i * .13f, 1.23f, 1.07f}, {.071f, .28f, .05f}, carbon);
        }
        mark("platform");
        // Approach bridge with inset treads and suspended safety lines.
        for (int j = 0; j < 12; j++) {
            float z = 5.1f + j * 1.19f;
            box({0, -.2f, z}, {3.8f, .56f, 1.17f}, ink);
            box({0, .09f, z}, {2.82f, .042f, 1.146f}, steel, Deck);
            for (int f : {-1, 1}) {
                float x = f * 1.65f;
                box({x, .1f, z}, {.37f, .06f, 1.16f}, carbon);
                box({x - f * .315f, .123f, z}, {.052f, .022f, 1.12f}, gold);
                for (int n = 0; n < 9; n++)
                    box({x, .14f, z - .48f + n * .12f}, {.29f, .035f, .051f}, steel);
                if (!(j % 2)) {
                    box({x, .56f, z}, {.162f, 1.15f, .22f}, ink);
                    box({x, 1.08f, z}, {.18f, .23f, .225f}, brass);
                    box({x, 1.14f, z}, {.185f, .058f, .235f}, ice, Lamp);
                    for (float h : {.68f, .92f}) {
                        V last{x, h, z};
                        for (int n = 1; n <= 10; n++) {
                            V p{x, h - .135f * std::sin(n * pi / 10), z + 2.38f * n / 10};
                            beam(last, p, .017f, carbon);
                            last = p;
                        }
                    }
                }
            }
            if (j == 1 || j == 5 || j == 9)
                for (int f : {-1, 1})
                    beam({0, .135f, z - .27f}, {f * .52f, .135f, z + .02f}, .04f, ivory);
        }
    }
    void instrument() {
        auto ring = [&](float z, float i, float o, float half, uint32_t col, int k = Metal) {
            arc(hub + Z * z, X, Y, i, o, half, 0, 2 * pi, 144, col, k);
        };
        ring(0, 3.94f, 4.49f, .47f, carbon);
        ring(0, 4.47f, 4.54f, .35f, steel);
        ring(0, 3.8f, 3.95f, .31f, steel);
        ring(0, 3.77f, 3.81f, .32f, ice, Lamp);
        for (int side : {-1, 1}) {
            ring(side * .475f, 4.27f, 4.36f, .015f, brass);
            ring(side * .48f, 4, 4.048f, .011f, ice, Lamp);
        }
        for (int j = 0; j < 48; ++j) {
            float a = 2 * pi * j / 48;
            V n = X * std::cos(a) + Y * std::sin(a), t = cross(Z, n);
            auto col = j % 12 <= 1 ? brass : (j % 4 == 0 ? steel : ivory);
            arc(hub, X, Y, 4.083f, 4.48f, .512f, a - .061f, .122f, 4, col);
            arc(hub, X, Y, 4.52f, 4.61f, .39f, a - .061f, .122f, 4, ink);
            for (float z : {-.527f, .527f}) {
                block(hub + n * 4.185f + Z * z, n * .039f, t * .12f, Z * .011f, ink);
                for (float shift : {-.18f, .18f})
                    block(hub + n * 4.38f + t * shift + Z * z, n * .026f, t * .026f, Z * .014f, carbon);
            }
            if (j % 6 == 0) {
                block(hub + n * 4.31f, n * .37f, t * .29f, Z * .61f, ink);
                for (float z : {-.64f, .64f}) {
                    block(hub + n * 4.31f + Z * z, n * .225f, t * .17f, Z * .053f, brass);
                    block(hub + n * 4.31f + Z * (z * 1.095f), n * .158f, t * .046f, Z * .013f, ice,
                          Lamp);
                }
            }
        }
        mark("frame", hub);
        for (int j = 0; j < 6; ++j) {
            float a = j * pi / 3;
            arc(hub, X, Y, 3.42f, 3.58f, .18f, a, .938f, 30, brass, Rotor);
            arc(hub, X, Y, 3.38f, 3.42f, .12f, a, .938f, 30, gold, Beacon);
            for (int n = 0; n < 15; n++) {
                float k = a + .064f * n;
                V l = X * std::cos(k) + Y * std::sin(k);
                block(hub + l * 3.49f, l * (n % 5 ? .035f : .081f), cross(l, Z) * .01f, Z * .19f,
                      n % 5 ? ink : ivory, Rotor);
            }
        }
        mark("rotor", hub);
        for (int i : {1, -1}) {
            V d = unit(X * .48f + Z * (i * .87f));
            arc(hub, d, Y, 2.64f, 2.72f, .038f, 0, 2 * pi, 128, ivory, Dial);
            arc(hub, d, Y, 2.6f, 2.635f, .04f, 0, 2 * pi, 128, ice, Filament);
        }
        mark("dials", hub);
        // A faceted suspended lens. Small gaps expose the inner illumination.
        for (int i = 0; i < 6; i++) {
            auto r = [](float a) { return X * std::cos(a) + Z * std::sin(a); };
            auto a = r(i * pi / 3), b = r((i + 1) * pi / 3);
            for (float f : {-1.f, 1.f}) {
                auto off = (a + b) * .06f + Y * (f * .065f);
                V p = hub + Y * (f * 1.61f), q = hub + a * .88f, w = hub + b * .88f;
                triangle(p, q, w, ice, Heart);
                triangle(p + off, q + off, w + off, i % 2 ? brass : gold, Dial);
                beam(p + off, q + off, .025f, ink, Dial);
                beam(q + off, w + off, .03f, carbon, Dial);
            }
        }
    }
    void landscape() {
        // Layered ridged terrain, with a navigable inlet between the near cliffs.
        for (int layer = 0; layer < 4; layer++) {
            auto point = [&](int i, int j) {
                float a = 2 * pi * i / 360, q = j / 16.f, l = layer * 5.31f;
                float r = 31 + layer * 37 + q * (16 + layer * 4) + std::sin(a * 7 + l) * 5 +
                          std::cos(a * 17 - l) * 2;
                float rough = std::sin(a * 13 + l + q * .8f) * .24f +
                              std::sin(a * 27 + q * 2 + l) * .112f +
                              std::cos(a * 51 + l + q * 4) * .073f + std::sin(a * 101 - q * 8) * .042f;
                float h = (.79f + .31f * std::cos(5 * a + l) + std::sin(3 * a + l) * .22f + rough) *
                          (14 + layer * 8.3f);
                if (!layer)
                    h *= std::pow(std::abs(std::cos(a - .32f)), 1.75f);
                float top = 1 - std::abs(q - .75f) * (q > .75f ? 4.f : 1.7f);
                return V{r * std::cos(a), -11 + top * h, r * std::sin(a)};
            };
            for (int i = 0; i < 360; ++i)
                for (int j = 0; j < 16; j++) {
                    auto a = point(i, j), b = point(i + 1, j), c = point(i + 1, j + 1),
                         d = point(i, j + 1);
                    quad(a, b, c, d, 0x3d5267, Terrain);
                }
        }
    }
    void stations() {
        for (int j = 0; j < 13; j++) {
            auto p = signalPosition(j);
            float w = 1 + (j % 3) * .3f;
            box(p - Y * 5, {w, 10, w}, ink);
            box(p - Y * .75f, {w + .14f, 1.f, w + .14f}, ivory);
            box(p, {w + .3f, .25f, w + .3f}, carbon);
            box(p - Y * .24f, {w + .2f, .09f, w + .2f}, ice, Lamp);
            if (j % 3 != 1 && j != 8) {
                box(p + Y * 2, {.14f, 4, .14f}, steel);
                box(p + Y * 4, {.12f, .27f, .12f}, gold, Lamp);
                for (int i = 0; i < 3; i++)
                    box(p + Y * (1.7f + i * .4f), {.75f, .082f, .082f}, ivory);
            }
            mark(tower(j), p);
        }
    }
    Mesh() {
        v.reserve(230000);
        base();
        mark("bridge", {0, 0, 4.5f});
        instrument();
        mark("lens", hub);
        stations();
        box({}, one, ivory);
        mark("cube");
        disk({}, .5f, 1, steel);
        mark("column");
        disk({}, .32f, .56f, ice, Lamp);
        for (float y : {-.32f, .32f})
            disk({0, y, 0}, .38f, .1f, brass);
        mark("lantern");
        shadowCount = uint32_t(v.size());
        landscape();
        mark("coast", {}, false);
        skyStart = uint32_t(v.size());
        triangle({-1, -1, 0}, {3, -1, 0}, {-1, 3, 0}, snow, Sky);
        mark("sky", {}, false);
    }
};
} // namespace view
