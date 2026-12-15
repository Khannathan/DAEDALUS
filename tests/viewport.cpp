#include "../engine/scene.hpp"
#include <iostream>
using namespace view;
int main(int argc, char **argv) try {
    Session s;
    auto initial = s.current;
    s.run("DVIEW 1\r\n# comment\r\ncamera.set 30 5 16 40\ncamera.target 3 2 -1\ncamera.pan 2 "
          "1\ncamera.zoom 0.9\ncamera.orbit 366 3\ntime.set 3.35\nmode.set 2\nlight.set 2\nexposure.set "
          "1.7\ngrid.set 1\n");
    auto state = s.current;
    check(state.yaw == 36 && state.pitch == 8 && state.mode == 2 && state.grid == 1, "Commands");
    Session parsed;
    parsed.run(state.encode());
    check(parsed.current == state, "Lossless snapshot");
    s.apply("undo");
    check(!s.current.grid, "Undo");
    auto before = s;
    for (auto bad :
         {"bad", "DVIEW 1", "DVIEW 2\nreset", "DVIEW 1\nmode.set 0.5", "DVIEW 1\nreset\nlight.set 3",
          "DVIEW 1\ncamera.orbit nan 1", "DVIEW 1\nreset trailing", "DVIEW 1\ntime.set -0.5",
          "DVIEW 1\nmode.set 0\nexec", "DVIEW 1\ncamera.zoom 0", "DVIEW 1\nexposure.set inf"}) {
        bool rejected = false;
        try {
            s.run(bad);
        } catch (std::exception &) {
            rejected = true;
        }
        check(rejected && s.current == before.current && s.undo == before.undo && s.redo == before.redo,
              "Atomic rejection");
    }
    s.apply("redo");
    check(s.current == state, "Redo");
    s.apply("reset");
    check(s.current == initial, "Reset");
    for (int i = 0; i < 160; i++)
        s.apply("camera.orbit 2 20");
    check(s.undo.size() == 128 && s.current.pitch == 85, "History and bounds");
    check(argc == 2, "Examples folder required");
    vector<V> seen;
    for (auto name : {"Meridian", "Blue-hour", "Survey", "Detail"}) {
        Session t;
        t.load(fs::path(argv[1]) / (string(name) + ".dview"));
        V eye = t.current.eye();
        check(std::find(seen.begin(), seen.end(), eye) == seen.end(), "Duplicate preset");
        seen.push_back(eye);
    }
    Mesh m;
    check(m.v.size() > 30000 && m.v.size() % 3 == 0 && m.shadowCount < m.skyStart &&
              m.skyStart + 3 == m.v.size(),
          "Mesh sections");
    for (auto &v : m.v)
        check(std::isfinite(dot(v.pos, v.pos) + dot(v.n, v.n)), "Invalid geometry");
    std::cout << "Viewport command, snapshot and mesh checks passed\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
