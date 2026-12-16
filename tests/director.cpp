#include "../engine/cameras.hpp"
#include "../engine/vision.hpp"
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
void construction() {
    Editor e;
    e.read("DSCENE 1\nscene.empty\nentity.add dock - cube \"Deck\"\nentity.add base - group "
           "\"Base\"\nentity.position base 3 4 0\nentity.add lamp base cube \"Lamp\"\nentity.position "
           "lamp 1 0 0\nentity.select base\nscene.end\n");
    auto &s = e.current;
    auto before = s.encode();
    e.patch("selection.add lamp\nselection.linear row 3 2 0 0");
    check(s.nodes.size() == 9 && s.selection().size() == 3 &&
              s.resolve().at("row.3.lamp").matrix.p.x == 10,
          "Linear tree");
    auto after = s.encode();
    e.apply("undo");
    check(s.encode() == before, "Atomic undo");
    e.apply("redo");
    check(s.encode() == after, "Redo");
    e.apply("undo");
    deny([&] { e.patch("selection.linear overflow 2047 1 0 0"); });
    deny([&] { e.patch("selection.linear duplicate 1 1 0 0\nselection.mirror duplicate x 0"); });
    deny([&] { e.patch("selection.radial bad 1.5 z 0 0 0 30"); });
    check(s.encode() == before, "Rejected edits leaked");
    e.patch("selection.radial ring 3 y 0 4 0 90");
    auto point = s.resolve().at("ring.1.lamp").matrix.p;
    check(length(point - V{0, 4, -4}) < .001f, "Radial world transform");
    e.apply("undo");
    e.patch("selection.mirror reflected x 0");
    check(s.resolve().at("reflected.1.lamp").matrix.p.x == -4, "Reflected child");
    e.apply("undo");
    e.patch("entity.position base -1 4 0\nselection.surface dock 0.25");
    Survey q(s);
    check(std::abs(q.box("base").lo.y - q.box("dock").hi.y - .25f) < .001f, "Surface");
    e.apply("undo");
    e.patch("selection.linear line 2 3 0 0\nentity.position line.1 4 7 0\nselection.add "
            "base\nselection.align y max\nselection.distribute x");
    check(s.at("line.1").tr.position.x == 6 && s.at("base").tr.position.y == 7, "Distribute or align");
    auto saved = s.encode();
    check(parseScene(saved, {}, false).encode() == saved, "Array persistence");
}
void surveys() {
    auto s = parseScene("DSCENE 1\nscene.empty\nentity.add cube - cube \"Block\"\nentity.add target - "
                        "cube \"Target\"\nentity.position target 0 0 -3\nscene.end\n",
                        {}, false);
    auto header = "DQUERY 1\nscene.require " + s.fingerprint() + "\n";
    auto q = [&](string text) { return queryScene(s, header + text + "\nscene.end\n"); };
    auto data = q("probe.sight 0 0 3 target\nprobe.distance cube target\nprobe.width 0 0 -1.5 z "
                  "10\nprobe.grid target 0 0 3 4 1 2 1");
    for (auto token : {"\"firstBlocker\":\"cube\"", "\"pivots\":3", "\"width\":2", "\"rows\":[\"01\"]"})
        check(data.find(token) != string::npos, "Bad survey " + data);
    auto trial = q("entity.visible cube 0\nprobe.sight 0 0 3 target");
    check(trial.find("\"firstBlocker\":null") != string::npos && s.at("cube").visible, "Trial leaked");
    check(q("probe.grid target 0 0 3 .1 .1 32 32").find("\"samples\":1024") != string::npos,
          "Grid capacity");
    deny([&] { q("probe.grid target 0 0 3 .1 .1 32 32\nprobe.ray 0 0 0 1 1 1"); });
    deny([&] { q("probe.ray 0 0 0 0 0 0"); });
    deny([&] { q("probe.width 0 0 1 y 2"); });
    deny([&] { q("probe.audit\nentity.remove target"); });
    deny([&] { queryScene(s, header + "entity.remove target\nprobe.audit\nscene.end", false); });
    s.protectedIds["cube"] = true;
    deny([&] { q("probe.audit"); });
    header = "DQUERY 1\nscene.require " + s.fingerprint() + "\n";
    deny([&] { q("entity.remove cube\nprobe.audit"); });
    check(percentile({5, 9, 4, 1, 3}, .5) == 4 && percentile({1, 2, 3, 4, 5}, .95) == 5,
          "Timing distribution");
}
void delivery() {
    check(b64("f") == "Zg==" && b64("fo") == "Zm8=" && b64("foo") == "Zm9v", "Image encoding");
    auto packet = claudeInput("A\n\"B\"\\", {"123456789", "987654321"});
    check(packet.find("MTIzNDU2Nzg5") < packet.find("OTg3NjU0MzIx") &&
              packet.find("A\\u000a\\\"B\\\"\\\\") != string::npos,
          "Image packet");
    EventReader reader{packet, 0, {}};
    reader.value();
    check(!reader.peek(), "Trailing packet data");
    auto raw = R"({"type":"assistant","message":{"type":"result","result":"PASS"}}
{"type":"result","subtype":"success","is_error":false,"result":"# SEEN 12345 67890\n\u2605\nREQUEST CHANGES"})";
    auto reply = claudeReply(raw);
    check(reply.ends_with("REQUEST CHANGES") && receipt(reply, "12345 67890") &&
              !receipt(reply, "12345"),
          "Evidence receipt");
    deny([&] { claudeReply(string(raw) + "\n" + raw); });
    deny(
        [] { claudeReply(R"({"type":"result","is_error":true,"subtype":"success","result":"PASS"})"); });
    deny([] { claudeReply(R"({"type":"assistant","content":"PASS"})"); });
}
void experiments(const fs::path &dir) {
    Mission m;
    auto s = Scene::meridian();
    m.create(s, dir, "Test a new assembly", false, true, 0);
    m.render = mock;
    int authors = 0, reviews = 0;
    m.client = [&](bool, bool author, const string &prompt, const fs::path &) {
        auto survey = [](const Scene &scene) {
            return "DQUERY 1\nscene.require " + scene.fingerprint() + "\n";
        };
        if (author) {
            ++authors;
            if (authors <= 2)
                return survey(s) + "entity.add test - cube \"Trial\"\nprobe.bounds test\nscene.end";
            check(prompt.find("Private trial") != string::npos && prompt.find("\"min\"") != string::npos,
                  "Missing trial data");
            return rehearsal(s);
        }
        ++reviews;
        if (reviews == 1)
            return survey(m.candidate) + "entity.remove lens\nprobe.audit\nscene.end";
        if (reviews == 2) {
            check(prompt.find("Invalid trial operation") != string::npos, "Review edit accepted");
            return survey(m.candidate) + "probe.bounds demo.port\nscene.end";
        }
        check(prompt.find("\"max\"") != string::npos, "Missing reviewer measurement");
        return string("PASS");
    };
    m.run();
    check(m.stage == Stage::ready && m.corrections == 0 && authors == 3 && reviews == 3 &&
              !m.candidate.has("test") && m.candidate.has("lens"),
          "Trial sequencing");
    check(topChanges(m.candidate, m.diff.added).size() == 2 && m.diff.added.size() == 6,
          "Grouped highlights");
    Views v(m.candidate, &s);
    check(v.poses.size() == 4 && v.titles[2] != v.titles[3], "Focus selection");
    for (auto &pose : v.poses) {
        Session view;
        view.run(pose.encode());
    }
}
int main(int argc, char **argv) try {
    check(argc >= 2, "Supply test suite");
    string suite = argv[1];
    if (suite == "construction")
        construction();
    else if (suite == "surveys")
        surveys();
    else if (suite == "delivery")
        delivery();
    else if (suite == "protection")
        protection();
    else if (suite == "capacity")
        capacity();
    else {
        fs::path root = argc > 2 ? fs::path(argv[2]) : fs::temp_directory_path();
        fs::create_directories(root);
        auto path = root / ("scene-test-" + suite + "-" +
                            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        if (suite == "experiments")
            experiments(path);
        else if (suite == "loop")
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
