#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace view {
namespace fs = std::filesystem;
using std::string;
using std::vector;
constexpr float pi = 3.141592654f, rad = pi / 180;
struct V {
    float x = 0, y = 0, z = 0;
    V operator+(V b) const { return {x + b.x, y + b.y, z + b.z}; }
    V operator-(V b) const { return {x - b.x, y - b.y, z - b.z}; }
    V operator*(float a) const { return {x * a, y * a, z * a}; }
    bool operator==(const V &) const = default;
};
inline V cross(V a, V b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline float dot(V a, V b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline V unit(V a) {
    return a * (1 / std::sqrt(std::max(.00000001f, dot(a, a))));
}
inline void check(bool v, const string &reason) {
    if (!v)
        throw std::runtime_error(reason);
}
inline float turn(float x) {
    return x - 360 * std::floor((x + 180) / 360);
}
struct State {
    float yaw = 18, pitch = 5, radius = 19, fov = 42;
    V target{0, 3.55f, 0};
    int light = 0;
    float time = 0, exposure = 1;
    int grid = 0, mode = 0;
    bool operator==(const State &) const = default;
    V direction() const {
        return V{std::sin(yaw * rad) * std::cos(pitch * rad), std::sin(pitch * rad),
                 std::cos(yaw * rad) * std::cos(pitch * rad)} *
               (-1);
    }
    V right() const { return unit(cross(direction(), {0, 1, 0})); }
    V up() const { return cross(right(), direction()); }
    V eye() const { return target - direction() * radius; }
    void orbit(float dx, float dy) {
        yaw = turn(yaw + dx);
        pitch = std::clamp(pitch + dy, -20.f, 85.f);
    }
    void pan(float dx, float dy) {
        auto t = target + right() * dx + up() * dy;
        target = {std::clamp(t.x, -30.f, 30.f), std::clamp(t.y, -5.f, 25.f),
                  std::clamp(t.z, -30.f, 30.f)};
    }
    void zoom(float factor) { radius = std::clamp(radius * factor, 3.f, 75.f); }
    string encode() const {
        std::ostringstream s;
        s.imbue(std::locale::classic());
        s << std::setprecision(9) << "DVIEW 1\n"
          << "camera.set " << yaw << " " << pitch << " " << radius << " " << fov << "\n"
          << "camera.target " << target.x << " " << target.y << " " << target.z << "\n"
          << "light.set " << light << "\nexposure.set " << exposure << "\ntime.set " << time
          << "\ngrid.set " << grid << "\nmode.set " << mode << "\n";
        return s.str();
    }
};
struct Session {
    State current;
    vector<State> undo, redo;
    static void push(vector<State> &stack, State old) {
        if (stack.size() >= 128)
            stack.erase(stack.begin());
        stack.push_back(old);
    }
    void apply(const string &line, bool record = true) {
        std::istringstream in(line);
        in.imbue(std::locale::classic());
        string op, extra;
        in >> op;
        auto num = [&](float lo, float hi) {
            float a;
            string token;
            in >> token;
            std::istringstream value(token);
            value.imbue(std::locale::classic());
            check(bool(value >> a) && value.eof() && std::isfinite(a) && a >= lo && a <= hi,
                  op + " / value outside the allowed range");
            return a;
        };
        auto opt = [&](int hi) {
            auto v = num(0, float(hi));
            check(v == std::floor(v), op + " needs a whole number");
            return int(v);
        };
        auto end = [&] { check(!(in >> extra), op + " / extra arguments"); };
        if (op == "undo" || op == "redo") {
            end();
            auto &from = op == "undo" ? undo : redo;
            auto &to = op == "undo" ? redo : undo;
            check(!from.empty(), "No " + op + " available");
            push(to, current);
            current = from.back();
            from.pop_back();
            return;
        }
        auto s = current;
        if (op == "reset")
            s = State{};
        else if (op == "camera.set") {
            s.yaw = num(-180, 180);
            s.pitch = num(-20, 85);
            s.radius = num(3, 75);
            s.fov = num(20, 80);
        } else if (op == "camera.target")
            s.target = {num(-30, 30), num(-5, 25), num(-30, 30)};
        else if (op == "camera.orbit") {
            float dx = num(-720, 720), dy = num(-180, 180);
            s.orbit(dx, dy);
        } else if (op == "camera.pan") {
            float dx = num(-50, 50), dy = num(-50, 50);
            s.pan(dx, dy);
        } else if (op == "camera.zoom")
            s.zoom(num(.02f, 20));
        else if (op == "camera.preset") {
            switch (opt(3)) {
            case 0: {
                State d;
                s.yaw = d.yaw;
                s.pitch = d.pitch;
                s.radius = d.radius;
                s.target = d.target;
                s.fov = d.fov;
                break;
            }
            case 1:
                s.yaw = 0;
                s.pitch = -3;
                s.radius = 15;
                s.fov = 49;
                s.target = {0, 3.9f, 0};
                break;
            case 2:
                s.yaw = -42;
                s.pitch = 34;
                s.radius = 24;
                s.fov = 43;
                s.target = {0, 2, 1};
                break;
            case 3:
                s.yaw = 65;
                s.pitch = 5;
                s.radius = 10;
                s.fov = 35;
                s.target = {0, 4.9f, 0};
                break;
            }
        } else if (op == "light.set")
            s.light = opt(2);
        else if (op == "exposure.set")
            s.exposure = num(.25, 3);
        else if (op == "grid.set")
            s.grid = opt(1);
        else if (op == "mode.set")
            s.mode = opt(2);
        else if (op == "time.set")
            s.time = num(0, 86400);
        else
            throw std::runtime_error("Unknown viewport command: " + op);
        end();
        if (current != s) {
            if (record) {
                push(undo, current);
                redo.clear();
            }
            current = s;
        }
    }
    void run(const string &body) {
        check(body.size() <= 65536 && body.find('\0') == string::npos, "Invalid command buffer");
        std::istringstream in(body);
        string line;
        Session next = *this;
        int lineNum = 0, n = 0;
        while (std::getline(in, line)) {
            ++lineNum;
            if (line.ends_with('\r'))
                line.pop_back();
            if (lineNum == 1) {
                check(line == "DVIEW 1", "Expected DVIEW 1");
                continue;
            }
            if (line.empty() || line.front() == '#')
                continue;
            check(std::all_of(line.begin(), line.end(),
                              [](unsigned char c) { return (c >= 32 && c <= 126) || c == '\t'; }),
                  "Commands must be plain ASCII");
            check(++n <= 256 && line.size() <= 512, "Command budget exceeded");
            try {
                next.apply(line);
            } catch (std::exception &e) {
                throw std::runtime_error("Line " + std::to_string(lineNum) + ": " + e.what());
            }
        }
        check(n > 0, "No viewport commands");
        *this = std::move(next);
    }
    void load(fs::path p) {
        check(fs::is_regular_file(p) && fs::file_size(p) <= 65536, "Select a small .dview file");
        std::ifstream in(p, std::ios::binary);
        check(bool(in), "Cannot open command file");
        string data{std::istreambuf_iterator<char>(in), {}};
        check(data.size() == fs::file_size(p), "Incomplete read");
        run(data);
    }
};
struct Push {
    V eye;
    float aspect;
    V front;
    float lens;
    V right;
    float time;
    V up;
    float light;
    V sun;
    float exposure;
    V shadowRight;
    float grid;
    V shadowUp;
    float mode;
};
static_assert(sizeof(Push) == 112);
inline Push constants(const State &s, int w, int h) {
    V sun = unit(s.light == 0   ? V{-.77f, .195f, -.8f}
                 : s.light == 1 ? V{.58f, 1, .43f}
                                : V{.38f, .32f, -1});
    V r = unit(cross({0, 1, 0}, sun));
    return {s.eye(),
            float(w) / h,
            s.direction(),
            std::tan(s.fov * rad * .5f),
            s.right(),
            s.time,
            s.up(),
            float(s.light),
            sun,
            s.exposure,
            r,
            float(s.grid),
            cross(sun, r),
            float(s.mode)};
}
} // namespace view
