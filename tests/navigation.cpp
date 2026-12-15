#include "../engine/navigation.hpp"
#include <iostream>

using namespace view;
using namespace std::chrono_literals;

int main() try {
    Editor e;
    Navigation nav;
    auto start = Navigation::Clock::time_point{};
    Scene initial = e.current;
    auto *objects = e.current.nodes.data();
    nav.begin(Gesture::Orbit, 50, 15);
    nav.move(e, 50, 15, 10, start);
    check(!nav.finish(12, start + 1s).measured() && e.undo.empty(), "Click created a gesture");

    nav.begin(Gesture::Orbit, 0, 0);
    nav.move(e, 10, 10, 100, start);
    Session ref;
    ref.apply("camera.orbit -2.9 2.9");
    check(e.current.camera == ref.current, "Command and mouse differ");
    for (int i = 1; i <= 16000; i++) {
        nav.move(e, 10 + i % 180, 10 + i % 35, 100 + i / 50, start + i * 125us);
        check(e.current.nodes.data() == objects && e.revision == 1 && e.undo.size() == 1,
              "Motion rebuilt the scene or grew history");
    }
    auto orbit = nav.finish(221, start + 2s);
    check(orbit.kind == Gesture::Orbit && orbit.measured() && orbit.fps() == 60.5 &&
              orbit.refreshHistory,
          "Incorrect orbit measurement");
    check(!nav.finish(300, start + 3s).measured(), "Repeated capture loss");
    auto moved = e.current;
    check(moved.camera != initial.camera && moved.nodes == initial.nodes, "Motion affected entities");
    e.apply("undo");
    check(e.current == initial && e.undo.empty(), "Single undo did not restore camera");
    e.apply("redo");
    check(e.current == moved, "Redo failed");

    nav.begin(Gesture::Pan, 50, 50);
    nav.move(e, 40, 30, 301, start);
    auto pan = nav.finish(310, start + 100ms);
    check(!pan.measured() && !pan.refreshHistory && e.undo.size() == 2, "Short pan");
    check(e.current.camera.target != moved.camera.target && e.current.camera.yaw == moved.camera.yaw,
          "Pan affected orientation");
    e.apply("undo");
    nav.begin(Gesture::Orbit, 0, 0);
    nav.move(e, 3000, 2000, 310, start);
    check(e.current.camera.pitch == 85 && e.redo.empty(), "Pitch or redo");
    check(nav.finish(360, start + 1s).refreshHistory, "Redo button left enabled");
    auto count = e.undo.size();
    nav.begin(Gesture::Orbit, 1, 1);
    nav.move(e, 1, 100, 360, start);
    check(!nav.finish(420, start + 1s).measured() && e.undo.size() == count,
          "Clamped gesture created history");
    auto camera = e.current.camera;
    check(!Navigation::wheel(e, 1) && e.current.camera.radius < camera.radius, "Wheel zoom");
    e.apply("undo");
    check(e.current.camera == camera, "Wheel undo");
    std::cout << "Orbit, pan, measurement, capture loss, zoom and history passed\n";
    return 0;
} catch (const std::exception &err) {
    std::cerr << err.what() << '\n';
    return 1;
}
