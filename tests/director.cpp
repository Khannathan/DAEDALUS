#include "../engine/director.hpp"
#include <iostream>
using namespace view;
using namespace view::director;
template <class F> void deny(F f) {
    try {
        f();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Unexpected approval");
}
string edit(const Scene &s, string commands) {
    return "DPATCH 1\nscene.require " + s.fingerprint() + "\n" + commands + "\nscene.end";
}
void protection() {
    auto s = Scene::meridian();
    s.protectedIds["lens"] = false;
    auto saved = s.encode();
    check(parseScene(saved, {}, false).encode() == saved, "Lock persistence");
    for (auto command :
         {"entity.name lens \"Changed\"", "entity.visible observatory 0", "entity.turn instrument 10",
          "entity.parent lens -", "entity.remove lens", "entity.remove observatory",
          "entity.select instrument\nselection.move world x 1 0", "scene.protect lens tree",
          "camera.orbit 1 1"}) {
        deny([&] { validate(s, edit(s, command)); });
    }
    validate(s, edit(s, "entity.add child lens cube \"Child\""));
    auto previous = s;
    s.protectedIds["instrument"] = true;
    for (auto command : {"entity.add child lens cube \"Child\"", "entity.parent bridge instrument",
                         "entity.remove rotor", "entity.visible dials 0", "entity.lamps ring amber"}) {
        deny([&] { validate(s, edit(s, command)); });
    }
    deny([&] { validate(s, edit(previous, "entity.remove bridge")); });
    deny([&] { validate(s, "DPATCH 1\nentity.remove bridge\nscene.end\n"); });
    auto out = validate(
        s,
        edit(s,
             "entity.name platform \"Dock\"\nentity.remove bridge\nentity.add lamp - lantern \"Lamp\""));
    auto diff = Delta(s, out);
    check(diff.modified.contains("platform") && diff.removed.contains("bridge") &&
              diff.added.contains("lamp"),
          "Change report");
    check(inspection(s).find("scene.protect instrument tree") != string::npos, "Missing lock context");
}
void capacity() {
    Scene s;
    for (int i = 0; i < 2048; i++) {
        auto id = "n" + std::to_string(i);
        s.nodes.push_back({id,
                           "-",
                           "cube",
                           string(48, 'x'),
                           {{.12345678f, -1.12345f, 1.00002f}, {11.231f, 123.456f, 0}}});
        s.protectedIds[id] = true;
        s.nodes.back().turn = Turntable{17};
        if (i)
            s.secondary.push_back(id);
        else
            s.selected = id;
    }
    auto text = s.encode();
    check(text.size() > 262144 && parseScene(text, {}, false).encode() == text, "Full scene reload");
    check(Mesh::assemble(s, geometry().mesh.sections).size() == 2049, "Full scene instance count");
    deny([&] { validate(s, edit(s, "entity.add overflow - group \"Overflow\"")); });
}
Evidence mock(const Scene &s, const fs::path &d) {
    store(d / "scene.dscene", s.encode());
    return {s.fingerprint(), {0, 0, 0, 255}};
}
void loop(const fs::path &dir) {
    Editor editor;
    auto &s = editor.current;
    s.protectedIds["lens"] = false;
    Mission m;
    m.create(s, dir, "Build a beacon", false, true, 3);
    m.render = mock;
    int authors = 0, reviews = 0;
    m.client = [&](bool codex, bool author, const string &prompt, const fs::path &) {
        check(codex == author, "Wrong provider");
        if (author) {
            authors++;
            if (authors == 1)
                return edit(s, "entity.remove instrument");
            if (authors == 2)
                check(prompt.find("Validation failed") != string::npos, "Missing validation feedback");
            if (authors == 3)
                check(prompt.find("Please use amber") != string::npos, "Missing independent feedback");
            if (authors == 4)
                check(prompt.find("Raise it") != string::npos, "Missing human feedback");
            return edit(s, "entity.add beacon - lantern \"Beacon\"\nentity.lamps beacon " +
                               string(authors == 2 ? "mint" : "amber") +
                               (authors == 4 ? "\nentity.position beacon 0 5 0" : ""));
        }
        check(prompt.find("Proposed world bounds") != string::npos, "Missing reviewer context");
        return string(++reviews == 1 ? "Please use amber\nREQUEST CHANGES" : "No issues\nPASS");
    };
    m.run();
    check(m.stage == Stage::ready && m.corrections == 2 && !s.has("beacon"), "Isolation or corrections");
    m.revise("Raise it");
    m.run();
    check(authors == 4 && reviews == 3 && m.stage == Stage::ready, "Director revision loop");
    deny([&] { m.revise("One more"); });
    editor.apply("entity.visible bridge 0");
    deny([&] { m.accept(editor); });
    editor.apply("undo");
    editor.current.camera.yaw += 3;
    auto before = editor.current.encode();
    m.candidate.at("lens").visible = false;
    deny([&] { m.accept(editor); });
    m.candidate.at("lens").visible = true;
    m.accept(editor);
    check(s.at("beacon").tr.position.y == 5 && editor.undo.size() == 1, "Atomic application");
    auto after = s.encode();
    bool found = false;
    for (auto &d : fs::directory_iterator(dir))
        if (fs::exists(d.path() / "before.dscene")) {
            check(readScene(d.path() / "before.dscene") == before &&
                      readScene(d.path() / "accepted.dscene") == after,
                  "Recovery files");
            found = true;
        }
    check(found && fs::exists(dir / "decision.txt"), "Missing recovery");
    editor.apply("undo");
    check(s.encode() == before, "Undo");
    editor.apply("redo");
    check(s.encode() == after, "Redo");
    deny([&] { m.accept(editor); });
}
void stops(const fs::path &dir) {
    Editor e;
    auto before = e.current.encode();
    Mission demo;
    demo.create(e.current, dir / "demo", "Signals", true, true, 3);
    demo.render = mock;
    demo.run();
    check(demo.stage == Stage::ready && demo.diff.added.size() == 6, "Bad rehearsal");
    deny([&] { demo.accept(e); });
    demo.decide(Stage::rejected);
    Mission m;
    m.create(e.current, dir / "other", "Signals", false, false, 0);
    m.render = mock;
    int calls = 0;
    m.client = [&](bool codex, bool author, const string &, const fs::path &) {
        check(codex != author, "Swapped roles");
        if (++calls == 2)
            throw std::runtime_error("Usage limit");
        return author ? rehearsal(e.current) : string("Unclear");
    };
    deny([&] { m.run(); });
    check(m.stage == Stage::review, "Resume stage");
    m.run();
    check(m.stage == Stage::blocked && calls == 3, "Budget or review bypass");
    deny([&] { m.accept(e); });
    Mission paused;
    paused.create(e.current, dir / "pause", "Signals", false, true, 0);
    paused.checkpoint = []() { throw std::runtime_error("Canceled"); };
    deny([&] { paused.run(); });
    paused.decide(Stage::canceled);
    deny([&] { paused.accept(e); });
    check(e.current.encode() == before && e.undo.empty(), "Original changed");
}
int main(int argc, char **argv) try {
    check(argc >= 2, "Supply test suite");
    string suite = argv[1];
    if (suite == "protection")
        protection();
    else if (suite == "capacity")
        capacity();
    else {
        fs::path root = argc > 2 ? fs::path(argv[2]) : fs::temp_directory_path();
        fs::create_directories(root);
        auto path = root / ("scene-test-" + suite + "-" +
                            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (suite == "loop")
            loop(path);
        else {
            check(suite == "stops" && fs::create_directory(path), "Invalid test");
            stops(path);
        }
        fs::remove_all(path);
    }
    std::cout << suite << " passed\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
