#include "../engine/gizmo.hpp"
#include <iostream>
using namespace view;
void closeTo(V a, V b) {
    check(length(a - b) < .0002f, "Expected " + vec(b) + " got " + vec(a));
}
void reject(Editor &e, string op) {
    auto before = e;
    bool failed = false;
    try {
        e.patch(op);
    } catch (const std::runtime_error &) {
        failed = true;
    }
    check(failed && before.current == e.current && before.undo == e.undo && before.redo == e.redo &&
              before.revision == e.revision,
          "Failed atomic reject " + op);
}
Editor sample() {
    Editor e;
    e.read("DSCENE 1\nscene.empty\nentity.add a - cube \"A\"\nentity.add b - cube "
           "\"B\"\nentity.position b 0 0 -2\ncamera.set 0 0 10 45\ncamera.target 0 0 0\nscene.end\n");
    return e;
}
void picking() {
    auto e = sample();
    auto &s = e.current;
    auto test = [&](int x, int y, string expected) {
        e.apply("selection.pick 800 600 " + std::to_string(x) + " " + std::to_string(y) + " replace",
                false);
        check(s.selected == expected, "Unexpected hit " + s.selected);
    };
    test(400, 300, "a");
    test(20, 20, "-");
    e.apply("entity.visible a 0");
    test(400, 300, "b");
    e.apply("entity.visible a 1");
    e.apply("entity.mesh a frame");
    test(400, 300, "b");
    test(705, 300, "a");
    e.apply("entity.add parent - group \"Hidden\"");
    e.apply("entity.parent a parent");
    e.apply("entity.visible parent 0");
    test(705, 300, "-");
    e.apply("selection.pick 800 600 400 300 toggle");
    check(s.selected == "b", "Toggle pick");
    e.apply("selection.pick 800 600 400 300 toggle");
    check(s.selected == "-", "Toggle off");
    reject(e, "selection.pick 800 600 800 100 replace");
    reject(e, "selection.pick 0 0 0 0 toggle");
    auto world = s.resolve();
    auto bounds = geometry().boxes(s, world, true);
    check(!bounds.at("parent").valid && !bounds.at("a").valid, "Hidden geometry");
    closeTo(bounds.at("b").lo, {-.5f, -.5f, -2.5f});
    closeTo(bounds.at("b").hi, {.5f, .5f, -1.5f});
    e.patch("entity.visible parent 1\nentity.mesh a cube\nentity.position a 3 0 0\nentity.turn parent "
            "90\ntime.set 1");
    closeTo(geometry().boxes(s, s.resolve(), true).at("parent").lo, {-.5f, -.5f, -3.5f});
    e.apply("entity.visible b 0");
    test(400, 300, "a");
}
void grouping() {
    Editor e;
    e.patch("entity.select instrument\nselection.add lens\nselection.add platform");
    auto &s = e.current;
    auto initial = s;
    check(s.roots() == vector<string>{"instrument", "platform"}, "Distinct roots");
    auto text = s.encode();
    check(parseScene(text, {}, false).encode() == text, "Selection persistence");
    e.apply("selection.move world y 1.28 .5");
    closeTo(s.resolve().at("lens").matrix.p, hub + Y * 1.5f);
    closeTo(s.at("lens").tr.position, {});
    e.apply("undo");
    check(s == initial, "Group undo");
    e.apply("selection.copy pair 2 0 0");
    check(s.nodes.size() == 29 && s.selection() == vector<string>{"pair.1", "pair.2"}, "Copy");
    closeTo(s.resolve().at("pair.1.lens").matrix.p, hub + X * 2);
    e.apply("selection.remove");
    check(s.nodes == initial.nodes, "Remove group");
    e.apply("undo");
    e.apply("undo");
    check(s == initial, "Restore");
    reject(e, "selection.copy pair 2000 0 0");
    reject(e, "selection.move world w 1 0");
    reject(e, "selection.scale local y -1 0");
    reject(e, "selection.grid -1");
    reject(e, "selection.move local x 1 -2");
    e.patch("selection.rotate world z 92 15");
    closeTo(s.at("platform").tr.position, {2.375f, 2.375f, 0});
    closeTo(s.resolve().at("lens").matrix.p, {-2.375f, 2.375f, 0});
    e.apply("selection.scale world all .96 .1");
    closeTo(s.resolve().at("lens").matrix.p, {-4.75f, 2.375f, 0});
    e.apply("selection.grid .5");
    closeTo(pivot(s.roots(), s.resolve()), {0, 2.5f, 0});
}
void spaces() {
    Editor e;
    auto &s = e.current;
    e.patch("entity.rotation instrument 0 90 0\nentity.scale instrument 2 1 3\nentity.select "
            "lens\nselection.move local x 2 0");
    closeTo(s.at("lens").tr.position, {1, 0, 0});
    closeTo(s.resolve().at("lens").matrix.p, hub - Z * 2);
    e.apply("selection.move world x 1 0");
    closeTo(s.resolve().at("lens").matrix.p, hub - Z * 2 + X);
    e.apply("selection.scale local x .22 .1");
    closeTo(s.at("lens").tr.scale, {1.2f, 1, 1});
    reject(e, "selection.rotate world y 45 0");
    e.patch(
        "entity.scale instrument 1 1 1\nentity.turn lens 20\ntime.set 1\nselection.rotate local x 90 0");
    auto m = s.resolve().at("lens").matrix;
    closeTo(m.y, {std::sin(110 * rad), 0, std::cos(110 * rad)});
    reject(e, "selection.scale world x 1 0");
    e.apply("selection.scale world y 1 0");
    closeTo(s.at("lens").tr.scale, {1.2f, 1, 2});
    e.patch("entity.select platform\nselection.rotate world y 90 0");
    closeTo(s.resolve().at("platform").matrix.x, {0, 0, -1});
}
void gestures() {
    auto e = sample();
    e.apply("entity.select a");
    e.apply("light.set 1");
    e.apply("undo");
    auto before = e;
    Manipulation drag;
    Tools t{Tool::Move, false, false, true};
    Overlay o(e.current, 800, 600, t);
    auto g = o.hit(450, 300);
    check(g.index == 0 && o.hit(200, 300).index == -1, "Axis picking");
    auto preview = [&] {
        drag.begin(e.current, g, t, 450, 300);
        for (int n = 1; n <= 100; ++n)
            drag.preview(e, 450 + n, 300);
        check(e.undo == before.undo && before.redo == e.redo, "Preview changed history");
    };
    preview();
    drag.finish(e, false);
    check(e.current == before.current && before.redo == e.redo, "Escape not reversible");
    preview();
    check(drag.finish(e, true), "Drag commit");
    auto other = before;
    other.apply("selection.move world x 1.38 0.5");
    check(e.current == other.current && e.undo.size() == before.undo.size() + 1 && e.redo.empty(),
          "Command equivalence");
    e.apply("undo");
    check(e.current == before.current, "Undo whole drag");
    e.apply("redo");
    check(e.current == other.current, "Redo whole drag");
    t.tool = Tool::Scale;
    Overlay scale(e.current, 800, 600, t);
    auto p = scale.center;
    auto u = scale.hit(p.x, p.y);
    check(u.index == 3, "Uniform scale");
    drag.begin(e.current, u, t, p.x, p.y);
    drag.preview(e, p.x, p.y + 200);
    check(!drag.finish(e, true) && e.current == other.current, "Invalid drag rollback");
    drag.begin(e.current, u, t, p.x, p.y);
    drag.preview(e, p.x, p.y - 49);
    drag.finish(e, true);
    closeTo(e.current.at("a").tr.scale, {1.5f, 1.5f, 1.5f});
    t.tool = Tool::Rotate;
    Overlay rings(e.current, 800, 600, t);
    p = rings.center;
    auto z = rings.hit(p.x + 54, p.y - 54);
    check(z.index == 2, "Rotation hit");
    drag.begin(e.current, z, t, p.x, p.y);
    drag.preview(e, p.x - 40, p.y - 40);
    drag.finish(e, true);
    closeTo(e.current.at("a").tr.rotation, {0, 0, 45});
}
int main(int argc, char **argv) try {
    string suite = argc > 1 ? argv[1] : "";
    if (suite == "picking")
        picking();
    else if (suite == "grouping")
        grouping();
    else if (suite == "spaces")
        spaces();
    else if (suite == "gestures")
        gestures();
    else
        return 2;
    std::cout << suite << " passed\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
