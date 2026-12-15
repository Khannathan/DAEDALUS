#pragma once
#include "simulation.hpp"
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
namespace yard {
using Color = uint32_t;
constexpr Color night = 0x0c1525, mint = 0x4cfade, amber = 0xffad3c;
inline Color shade(Color a, float f) {
    auto channel = [&](int shift) {
        return std::min(255u, unsigned(((a >> shift) & 255) * f)) << shift;
    };
    return channel(16) | channel(8) | channel(0);
}
inline Color mix(Color a, Color b, float t) {
    return shade(a, 1 - t) + shade(b, t);
}
struct Point {
    float x, y, d;
};
// Orthographic camera and a software depth buffer shared by the live game and captures.
struct Frame {
    int w, h;
    float s, cx, cy;
    std::vector<Color> rgb;
    std::vector<float> depth;
    Frame(int width = 960, int height = 540)
        : w(width), h(height), s(h / 11.8f), rgb(w * h), depth(w * h) {}
    Point project(float x, float y, float z) const {
        x -= cx;
        y -= cy;
        float back = .95f * y - .31225f * x;
        return {w * .5f + s * (.95f * x + .31225f * y), h * .53f - s * (.8f * back + .6f * z),
                .8f * z - .6f * back};
    }
    void px(int i, int j, float d, Color c) {
        int k = j * w + i;
        if (depth[k] <= d) {
            depth[k] = d;
            rgb[k] = c;
        }
    }
    void tri(Point a, Point b, Point c, Color col) {
        int x0 = std::max(0, int(std::min({a.x, b.x, c.x}))),
            x1 = std::min(w - 1, int(std::max({a.x, b.x, c.x})));
        int y0 = std::max(0, int(std::min({a.y, b.y, c.y}))),
            y1 = std::min(h - 1, int(std::max({a.y, b.y, c.y})));
        float dx = b.x - a.x, dy = b.y - a.y, ex = c.x - a.x, ey = c.y - a.y, det = dx * ey - dy * ex;
        if (std::abs(det) < .0001f)
            return;
        for (int j = y0; j <= y1; j++)
            for (int i = x0; i <= x1; i++) {
                float u = ((i - a.x) * ey - (j - a.y) * ex) / det,
                      v = ((j - a.y) * dx - (i - a.x) * dy) / det;
                if (u >= -.0001f && v >= -.0001f && u + v <= 1.0001f)
                    px(i, j, a.d + u * (b.d - a.d) + v * (c.d - a.d), col);
            }
    }
    void quad(Point a, Point b, Point c, Point d, Color col) {
        tri(a, b, c, col);
        tri(a, c, d, col);
    }
    void box(float x, float y, float z, float width, float length, float height, Color col) {
        float l = x - width / 2, r = x + width / 2, b = y - length / 2, t = y + length / 2;
        auto a = project(l, b, z), q = project(r, b, z), e = project(r, t, z), f = project(l, t, z);
        quad(a, q, e, f, col);
        if (height <= 0)
            return;
        auto g = project(l, b, z - height), u = project(r, b, z - height), v = project(r, t, z - height);
        quad(a, q, u, g, shade(col, .49));
        quad(q, e, v, u, shade(col, .7));
    }
    void ring(float x, float y, float z, float r, float inner, Color col) {
        auto p = [&](float i, float rad) {
            return project(x + std::cos(i) * rad, y + std::sin(i) * rad, z);
        };
        for (int i = 0; i < 64; i++) {
            float a = i * .09817477f, b = a + .09817477f;
            quad(p(a, r), p(b, r), p(b, inner), p(a, inner), col);
        }
    }
    void glow(Point p, float r, Color col, float alpha) {
        r *= s;
        for (int j = std::max(0, int(p.y - r)); j < std::min(h, int(p.y + r)); j++)
            for (int i = std::max(0, int(p.x - r)); i < std::min(w, int(p.x + r)); i++) {
                float a = 1 - ((p.x - i) * (p.x - i) + (p.y - j) * (p.y - j)) / (r * r);
                if (a > 0)
                    rgb[j * w + i] = mix(rgb[j * w + i], col, a * a * alpha);
            }
    }
    void ball(const World &a) {
        ring(a.x + .09, a.y - .1, .07, .53, 0, 0x152236);
        Point p = project(a.x, a.y, .53);
        float r = .46f * s;
        float si = std::sin(a.roll), co = std::cos(a.roll);
        for (int j = std::max(0, int(p.y - r)); j <= std::min(h - 1, int(p.y + r)); j++)
            for (int i = std::max(0, int(p.x - r)); i <= std::min(w - 1, int(p.x + r)); i++) {
                float x = (i - p.x) / r, y = (p.y - j) / r, q = 1 - x * x - y * y;
                if (q < 0)
                    continue;
                float z = std::sqrt(q), light = std::max(0.f, -.42f * x + .7f * y + .54f * z);
                float band = std::abs((x * .31f + y * .95f) * co + z * si);
                Color color = band < .20 ? 0xff6330 : band < .24 ? 0x5e3036 : 0xe4efff;
                color = shade(color, .45f + .76f * light);
                if (z < .32)
                    color = mix(color, 0x80cfff, .54f);
                if ((x + .28) * (x + .28) + (y - .45) * (y - .45) < .04)
                    color = 0xffffff;
                px(i, j, p.d + .46f * z, color);
            }
    }
    void draw(const World &a, bool overview = false) {
        cx = overview ? 0 : a.x * .6;
        cy = overview ? 0 : std::clamp(float(a.y) + 2.45f, -4.55f, 3.75f);
        s = h / (overview ? 16.7f : 11.8f);
        std::fill(depth.begin(), depth.end(), -1000.f);
        for (int j = 0; j < h; j++)
            std::fill_n(rgb.begin() + j * w, w, mix(0x1c3249, 0x090f20, j / float(h)));
        // Distant service rails, vent banks and lift shafts below the floating platform.
        for (int side : {-1, 1}) {
            for (int k = 0; k < 6; k++) {
                float x = side * (6.1f + k * 1.65f);
                for (int n = -4; n <= 4; n++) {
                    float y = n * 4.1f + (k % 3) * .93f,
                          top = -1.15f - ((n * n + 7 * k + side + 11) % 5) * .65f;
                    box(x, y, top, 1.48, 3.96, 5, k % 2 ? 0x26394e : 0x22354a);
                    for (int m = -3; m <= 3; m++)
                        box(x, y + m * .37f, top + .05f, 1.18, .17, .05, 0x17283c);
                    if ((k + n) % 3 == 0)
                        box(x, y - 1.54, top + .06, .7, .07, 0, 0xff914c);
                }
            }
            for (float d : {6.35f, 6.64f, 9.9f}) {
                box(side * d, 0, -.8, .21, 42, .45, 0x46627a);
                box(side * d, 0, -.78, .038, 42, 0, 0x6786a4);
            }
            for (int j = -4; j <= 4; j++)
                box(side * 7.8, j * 4, -.44, 5, .35, .48, 0x273e56);
        }
        box(0, 0, -.06, 10.7, 17.55, 2, 0x1a2737);
        for (int j = -8; j <= 8; j++)
            for (int i = -5; i < 5; i++) {
                float x = i + .5f;
                Color c = std::abs(x) > 4 ? 0x465f74 : ((i + j) % 2 ? 0x657e94 : 0x698298);
                box(x, j, 0, .984, .983, .05, c);
                for (float off : {-.39f, .39f})
                    box(x + off, j + .39, .005, .045, .045, 0, 0x304759);
            }
        for (int side : {-1, 1}) {
            for (float x : {1.63f, 3.85f})
                box(x * side, 0, .012, .044, 16.8, 0, 0xbcd2df);
            for (int i = -8; i <= 8; i++)
                box(side * 3.68, i, .014, .19, .06, 0, 0xbcd2df);
            for (int i = -4; i <= 4; i++) {
                box(side * 5.08, i * 1.9, .35, .42, 1.85, .6, 0x283e50);
                box(side * 5.08, i * 1.9, .36, .10, 1.43, 0, 0x66dce9);
            }
            for (float y : {-4.65f, 4.35f}) {
                float x = side * 4.24f;
                box(x - .1, y, .025, 1.52, 1.62, 0, 0x30465a);
                box(x, y, .95, 1.32, 1.32, .95, 0x243344);
                box(x, y, .98, 1.14, 1.15, .09, 0xe47638);
                for (int k = -1; k <= 1; k++)
                    box(x + k * .33, y, 1.04, .09, 1.14, .08, 0x90442b);
                box(x, y, 1.06, 1.15, .16, .03, 0xffb765);
            }
        }
        // Path markers.
        for (float y : {-5.3f, -1.28f, -.61f, 3.07f, 3.82f, 4.57f})
            for (int k : {-1, 1})
                quad(project(0, y + .22, .018), project(.46 * k, y, .018),
                     project(.46 * k, y - .13, .018), project(0, y + .09, .018), 0xccdfed);
        Color lamp = a.up() ? mint : amber;
        ring(0, -3, .02, 1.39, 0, 0x334356);
        ring(0, -3, .03, 1.26, 0, night);
        ring(0, -3, .04, 1.13, .99, lamp);
        ring(0, -3, .045, .88, 0, shade(lamp, .7));
        ring(0, -3, .05, .64, .56, lamp);
        for (int side : {-1, 1}) {
            box(3.52 * side, 1.35, 1.02, 3.04, .69, 1.02, 0x293c53);
            box(3.52 * side, 1.35, 1.04, 2.85, .45, .03, 0x59728b);
            box(2.29 * side, 1.35, 1.68, .62, .94, 1.68, 0x172a3b);
            box(2.29 * side, 1.35, 1.71, .43, .74, .05, lamp);
            for (int j = 0; j < 4; j++)
                box(side * (2.97 + j * .48), 1.35, 1.07, .18, .47, .04, 0x263e52);
        }
        box(0, 1.35, .02, 3.93, .62, 0, night);
        float z = a.up() ? .04f : 1.29f;
        box(0, 1.35, z, 3.94, .52, z, shade(lamp, .88));
        for (int k = -4; k < 5; k++) {
            float x = k * .42f;
            quad(project(x - .18, 1.09, z + .006), project(x, 1.09, z + .006),
                 project(x + .2, 1.61, z + .006), project(x + .02, 1.61, z + .006), night);
        }
        box(0, 1.07, z - .01, 3.89, .04, .12, lamp);
        for (int side : {-1, 1})
            glow(project(side * 2.29, 1.35, 1.78), .86, lamp, .32);
        for (int i = -4; i <= 4; i++)
            for (int j = 0; j < 2; j++)
                box(i * .32, 6.29 + j * .32, .03, .32, .32, 0, (i + j) % 2 ? 0xf4fbff : 0x112339);
        box(0, 7.43, .04, 2.9, 1.25, .03, 0x1e655d);
        for (int i = -1; i <= 1; i += 2) {
            box(i * 1.58, 7.1, 1.13, .19, 2.16, 1.13, 0x294557);
            box(i * 1.58, 7.1, 1.18, .17, 2.1, .1, mint);
        }
        ball(a);
    }
    void save(const std::filesystem::path &path) const {
        // Top-down, uncompressed 32-bit BMP.
        std::ofstream o(path, std::ios::binary);
        o.exceptions(std::ios::badbit | std::ios::failbit);
        auto put = [&](uint32_t x, int n = 4) {
            for (int i = 0; i < n; i++)
                o.put(char(x >> (8 * i)));
        };
        o << "BM";
        put(54 + w * h * 4);
        put(0);
        put(54);
        put(40);
        put(w);
        put(-h);
        put(1, 2);
        put(32, 2);
        put(0);
        put(w * h * 4);
        put(0);
        put(0);
        put(0);
        put(0);
        o.write((char *)rgb.data(), rgb.size() * 4);
        o.close();
    }
};
} // namespace yard
