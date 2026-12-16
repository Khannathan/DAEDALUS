#include "../engine/editor.hpp"
#include "../engine/scene.hpp"
#include <iostream>
using namespace view;
void near(V a, V b) {
    auto d = a - b;
    check(dot(d, d) < .000001f, "Unexpected transform " + vec(a) + " versus " + vec(b));
}
void reject(Editor &e, const string &body) {
    auto before = e;
    bool bad = false;
    try {
        e.read(body);
    } catch (std::runtime_error &) {
        bad = true;
    }
    check(bad && e.current == before.current && e.undo == before.undo && e.redo == before.redo &&
              e.revision == before.revision,
          "Rejection was not atomic: " + body.substr(0, 110));
}
void hierarchy() {
    Editor e;
    auto &s = e.current;
    check(s.nodes.size() == 23 && s.order("observatory").size() == 8, "Meridian hierarchy");
    e.patch("entity.visible bridge 0\nundo\nredo\nundo");
    check(s.at("bridge").visible && e.undo.empty(), "Patch history leaks into document");
    reject(e, "DPATCH 1\nundo\nscene.end");
    auto start = s;
    e.patch("entity.clone observatory west\nentity.position west -12 2 7\nentity.lamps west "
            "amber\nentity.rotation west 0 90 0\nentity.scale west 2 1 3\nentity.spin west -2");
    check(s.nodes.size() == 31 && s.at("west.rotor").parent == "west.instrument", "Clone remap");
    auto w = s.resolve();
    near(w.at("west.bridge").matrix.p, {1.5f, 2, 7});
    near(w.at("west.lens").matrix.p, {-12, 6.75f, 7});
    check(w.at("west.lens").lamps == "amber" && w.at("west.lens").speed == -2 &&
              w.at("lens").lamps == "original",
          "Inherited properties");
    auto copy = s;
    e.apply("undo");
    check(s == start, "Group undo");
    e.apply("redo");
    check(s == copy, "Group redo");
    e.apply("entity.visible west 0");
    check(!s.resolve().at("west.ring").visible && s.resolve().at("ring").visible, "Visibility");
    e.apply("entity.parent west.lens observatory");
    check(s.resolve().at("west.lens").visible, "Reparent");
    e.apply("entity.remove west");
    check(!s.has("west.rotor") && s.has("west.lens") && s.selected == "-", "Cascade");
    e.apply("undo");
    e.apply("entity.name west.lens \"Lens B\"");
    check(e.redo.empty() && s.at("west.lens").name == "Lens B", "Branch history and identity");
    e.apply("entity.frame instrument");
    near(s.camera.target, hub);
    auto revision = s.fingerprint();
    e.apply("camera.zoom 1.1");
    check(s.fingerprint() == revision, "View-independent revision");
    e.apply("entity.mesh west.lens cube");
    check(s.fingerprint() != revision, "Changed mesh revision");
}
void validation() {
    Editor e;
    e.apply("entity.visible bridge 0");
    e.apply("undo");
    for (auto cmd : {"entity.position ring nan 0 0",
                     "entity.rotation lens 0 inf 1",
                     "entity.scale ring 0 1 1",
                     "entity.lamps lens blue",
                     "entity.spin observatory 9",
                     "entity.turn bridge 361",
                     "entity.parent ring missing",
                     "entity.parent observatory lens",
                     "entity.parent lens lens",
                     "entity.clone observatory ring",
                     "entity.add ring - group \"Duplicate\"",
                     "entity.add / - group \"Bad ID\"",
                     "entity.remove nope",
                     "entity.name lens \"   \"",
                     "entity.visible lens true",
                     "entity.mesh lens file",
                     "entity.position ring 1 2 3 overflow",
                     "entity.select nope",
                     "entity.clone missing new",
                     "scene.require stale",
                     "exec example",
                     "entity.name lens \"truncated"}) {
        reject(e, string("DPATCH 1\nentity.position ring 1 0 0\n") + cmd + "\nscene.end\n");
    }
    for (auto bad : {"DSCENE 2\nscene.empty\nscene.end", "DSCENE 1\nscene.meridian",
                     "DSCENE 1\nscene.end", "DSCENE 1\nscene.empty\nscene.end\nreset",
                     "DPATCH 1\nscene.empty\nscene.end", "DVIEW 1\nentity.remove ring"})
        reject(e, bad);
    string deep = "DSCENE 1\nscene.empty\n";
    for (int i = 0; i < 25; ++i)
        deep += "entity.add n" + std::to_string(i) + " " + (i ? "n" + std::to_string(i - 1) : "-") +
                " group \"Group\"\n";
    reject(e, deep + "scene.end\n");
    string many = "DSCENE 1\nscene.empty\n";
    for (int i = 0; i < 2048; i++)
        many += "entity.add i" + std::to_string(i) + " - cube \"Object\"\n";
    e.read(many + "scene.end\n");
    check(e.current.nodes.size() == 2048, "Entity budget");
    reject(e, "DPATCH 1\nentity.clone i1 overflow\nscene.end\n");
}
void persistence(fs::path path) {
    Editor e;
    auto &s = e.current;
    auto original = s;
    e.read(readScene(path / "Twin-Horizons.dscene"));
    auto saved = s.encode();
    Editor load;
    load.read(saved);
    check(load.current.encode() == saved && s.report() == load.current.report(), "Stable scene export");
    e.apply("undo");
    check(s == original, "Undo document load");
    e.apply("redo");
    auto tree = s.rows();
    e.read(readScene(path / "Blue-hour.dview"));
    check(s.rows() == tree && s.camera.light == 2, "View compatibility");
    e.read(readScene(path / "Amber-Ring.dpatch"));
    check(s.at("instrument").lamps == "amber", "Patch applied");
    e.apply("undo");
    check(tree == s.rows(), "Single-step patch undo");
    e.patch("entity.name lens \"A \\\"quoted\\\" name\"");
    load.read(s.encode());
    check(load.current.at("lens").name == "A \"quoted\" name", "Quoted name");
    for (int i = 0; i < 135; i++)
        e.apply("camera.orbit 1 0");
    check(e.undo.size() == 128, "Bounded history");
}
void animation(fs::path path) {
    Editor e;
    e.read(readScene(path / "Orbit-Study.dpatch"));
    auto &s = e.current;
    check(s.at("halo").turn.has_value(), "Component missing");
    auto base = s.fingerprint();
    e.apply("time.set 0");
    near(s.resolve().at("north").matrix.p, {0, 2.6f, 5.6f});
    e.apply("time.set 3.75");
    near(s.resolve().at("north").matrix.p, {5.6f, 2.6f, 0});
    check(s.fingerprint() == base, "Animation changed authored data");
    Editor reload;
    reload.read(s.encode());
    check(s.report() == reload.current.report(), "Restored pose");
    e.apply("entity.turn halo 0");
    check(!s.at("halo").turn, "Turntable not removed");
    near(s.resolve().at("north").matrix.p, {0, 2.6f, 5.6f});
    e.apply("undo");
    check(s.report() == reload.current.report(), "Motion undo");
    Mesh m;
    for (auto &shape : shapes())
        check(shape == "group" || m.sections.contains(shape), "Missing mesh");
    auto objects = Mesh::assemble(s, m.sections);
    unsigned triangles = 0;
    for (auto &d : objects)
        triangles += d.part.count / 3;
    check(triangles > 90609, "Lantern geometry");
    e.apply("entity.visible halo 0");
    triangles = 0;
    for (auto &d : Mesh::assemble(s, m.sections))
        triangles += d.part.count / 3;
    check(triangles == 90609, "Hidden geometry still drawn");
}
int main(int argc, char **argv) try {
    check(argc == 3, "Test suite and examples directory required");
    string suite = argv[1];
    fs::path p(argv[2]);
    if (suite == "hierarchy")
        hierarchy();
    else if (suite == "validation")
        validation();
    else if (suite == "persistence")
        persistence(p);
    else if (suite == "animation")
        animation(p);
    else
        throw std::runtime_error("Bad suite");
    std::cout << suite << " passed\n";
    return 0;
} catch (std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
