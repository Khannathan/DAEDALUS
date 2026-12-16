#pragma once
#include "construction.hpp"
namespace view {
struct Arguments {
    std::istringstream in;
    Arguments(const string &line) : in(line) { in.imbue(std::locale::classic()); }
    string word() {
        string s;
        check(bool(in >> s), "Missing argument");
        return s;
    }
    string label() {
        string s;
        in >> std::ws;
        check(in.peek() == '"' && bool(in >> std::quoted(s)), "Expected double-quoted name");
        return s;
    }
    float number() {
        std::istringstream t(word());
        t.imbue(std::locale::classic());
        float a;
        check(bool(t >> a) && t.eof() && std::isfinite(a), "Expected a finite number");
        return a;
    }
    V xyz() { return {number(), number(), number()}; }
    bool boolean() {
        auto t = word();
        check(t == "0" || t == "1", "Expected 0 or 1");
        return t == "1";
    }
    void finish() {
        string s;
        check(!(in >> s), "Unexpected argument " + s);
    }
};
inline void sceneCommand(Scene &s, const string &line, bool validate = true) {
    Arguments args(line);
    auto op = args.word();
    if (op == "scene.require") {
        check(args.word() == s.fingerprint(),
              "The scene has changed. Inspect it again before applying this patch.");
    } else if (op == "entity.select") {
        s.select(args.word());
    } else if (op == "selection.add" || op == "selection.toggle") {
        auto id = args.word();
        if (op == "selection.toggle" || !s.chosen(id))
            s.toggle(id);
        else
            s.at(id);
    } else if (op == "selection.linear" || op == "selection.radial" || op == "selection.mirror" ||
               op == "selection.align" || op == "selection.distribute" || op == "selection.surface") {
        buildSelection(s, op, args);
    } else if (op == "selection.pick") {
        auto w = args.number(), h = args.number(), x = args.number(), y = args.number();
        auto mode = args.word();
        check(w >= 1 && w <= 32768 && h >= 1 && h <= 32768 && w == int(w) && h == int(h) &&
                  (mode == "replace" || mode == "toggle"),
              "Invalid pick size or mode");
        auto id = geometry().pick(s, int(w), int(h), x, y);
        if (mode == "replace")
            s.select(id);
        else if (id != "-")
            s.toggle(id);
    } else if (op == "selection.grid") {
        float step = args.number();
        check(step >= .001f && step <= 100, "Grid requires 0.001 to 100 metres");
        auto w = s.resolve();
        auto center = pivot(s.roots(), w);
        for (int i = 0; i < 3; ++i) {
            auto value = dot(center, axis(Affine{}, i));
            Change{Tool::Move, false, i, std::round(value / step) * step - value, 0}.apply(s);
        }
    } else if (op == "selection.remove") {
        removeChosen(s);
    } else if (op == "selection.copy") {
        auto prefix = args.word();
        copyChosen(s, prefix, args.xyz());
    } else if (op == "selection.move" || op == "selection.rotate" || op == "selection.scale") {
        auto space = args.word(), ax = args.word();
        check(space == "local" || space == "world", "Use local or world");
        int i = ax == "x" ? 0 : ax == "y" ? 1 : ax == "z" ? 2 : ax == "all" ? 3 : -1;
        Change{op == "selection.move"     ? Tool::Move
               : op == "selection.rotate" ? Tool::Rotate
                                          : Tool::Scale,
               space == "local", i, args.number(), args.number()}
            .apply(s);
    } else if (op == "entity.add" || op == "entity.define") {
        Entity e;
        e.id = args.word();
        e.parent = args.word();
        e.shape = args.word();
        if (op == "entity.define") {
            e.tr = {args.xyz(), args.xyz(), args.xyz()};
            e.visible = args.boolean();
            e.lamps = args.word();
            e.speed = args.number();
        }
        e.name = args.label();
        s.nodes.push_back(e);
        s.select(e.id);
    } else if (op.starts_with("entity.")) {
        auto id = args.word();
        auto &e = s.at(id);
        if (op == "entity.clone")
            s.clone(id, args.word());
        else if (op == "entity.remove") {
            auto ids = s.order(id);
            if (s.below(s.selected, id))
                s.select(e.parent);
            std::erase_if(s.secondary, [&](auto &n) { return s.below(n, id); });
            for (auto &gone : ids)
                s.protectedIds.erase(gone);
            std::erase_if(s.nodes,
                          [&](auto &n) { return std::find(ids.begin(), ids.end(), n.id) != ids.end(); });
        } else if (op == "entity.name")
            e.name = args.label();
        else if (op == "entity.parent")
            e.parent = args.word();
        else if (op == "entity.mesh")
            e.shape = args.word();
        else if (op == "entity.position")
            e.tr.position = args.xyz();
        else if (op == "entity.rotation")
            e.tr.rotation = args.xyz();
        else if (op == "entity.scale")
            e.tr.scale = args.xyz();
        else if (op == "entity.visible")
            e.visible = args.boolean();
        else if (op == "entity.lamps")
            e.lamps = args.word();
        else if (op == "entity.spin")
            e.speed = args.number();
        else if (op == "entity.turn") {
            float rate = args.number();
            if (rate == 0)
                e.turn.reset();
            else
                e.turn = Turntable{rate};
        } else if (op == "entity.frame") {
            auto w = s.resolve().at(id);
            auto t = w.matrix.p;
            check(std::abs(t.x) <= 30 && t.y >= -5 && t.y <= 25 && std::abs(t.z) <= 30,
                  "Outside Meridian camera target range");
            s.camera.target = t;
            s.camera.radius = std::clamp((e.shape == "group" || e.shape == "platform" ? 19.f : 14.f) *
                                             std::sqrt(dot(w.matrix.x, w.matrix.x)),
                                         3.f, 75.f);
            if (s.selected != id)
                s.select(id);
        } else
            throw std::runtime_error("Unknown entity command: " + op);
    } else {
        Session a;
        a.current = s.camera;
        a.apply(line, false);
        s.camera = a.current;
        return;
    }
    args.finish();
    if (validate)
        s.resolve();
}
inline string readScene(const fs::path &p) {
    check(fs::is_regular_file(p) && fs::file_size(p) <= 2097152,
          "Scene must be a regular file of at most 2 MiB");
    std::ifstream f(p, std::ios::binary);
    check(bool(f), "Cannot read file");
    string data{std::istreambuf_iterator<char>(f), {}};
    check(data.size() == fs::file_size(p), "Incomplete file");
    return data;
}
// A batch runs against an isolated copy. Only a fully validated batch enters history.
inline Scene parseScene(const string &text, const Scene &base, bool patch) {
    check(text.size() <= 2097152, "Scene file too large");
    std::istringstream lines(text);
    string line;
    int row = 0, count = 0;
    Scene s = base;
    vector<Scene> past, future;
    bool end = false, defining = false;
    std::set<string> defined;
    while (std::getline(lines, line)) {
        row++;
        if (line.ends_with('\r'))
            line.pop_back();
        try {
            if (row == 1) {
                check(line == (patch ? "DPATCH 1" : "DSCENE 1"), "Incorrect scene format");
                continue;
            }
            if (line.empty() || line[0] == '#')
                continue;
            check(!end && line.size() <= 768 && ++count <= 10000,
                  "Too many commands, oversized line or data after scene.end");
            check(std::all_of(line.begin(), line.end(),
                              [](unsigned char c) { return c >= 32 && c <= 126; }),
                  "Use printable ASCII in scene commands");
            if (!patch && count == 1) {
                check(line == "scene.empty" || line == "scene.meridian",
                      "Expected scene.empty or scene.meridian");
                s = line == "scene.empty" ? Scene{} : Scene::meridian();
                continue;
            }
            // Validate a contiguous block of definitions once. Keep parent-before-child ordering.
            if (!patch && (line.starts_with("entity.define ") || line.starts_with("entity.add "))) {
                if (!defining) {
                    defined = {"-"};
                    for (auto &e : s.nodes)
                        defined.insert(e.id);
                    defining = true;
                }
                sceneCommand(s, line, false);
                auto &e = s.nodes.back();
                check(s.nodes.size() <= entityLimit && defined.contains(e.parent) &&
                          defined.insert(e.id).second,
                      "Bad definition, parent or scene capacity");
                continue;
            }
            if (defining && line.starts_with("entity.turn ")) {
                Arguments args(line);
                args.word();
                if (args.word() == s.nodes.back().id && !s.nodes.back().turn) {
                    sceneCommand(s, line, false);
                    continue;
                }
            }
            if (defining) {
                s.resolve();
                defining = false;
            }
            if (!patch && line.starts_with("selection.add ")) {
                sceneCommand(s, line, false);
                continue;
            }
            if (!patch && line.starts_with("scene.protect ")) {
                Arguments args(line);
                args.word();
                auto id = args.word(), mode = args.word();
                args.finish();
                check(s.has(id) && (mode == "object" || mode == "tree") &&
                          s.protectedIds.emplace(id, mode == "tree").second,
                      "Invalid protection");
                continue;
            }
            if (line == "scene.end") {
                end = true;
                continue;
            }
            if (patch && (line == "undo" || line == "redo")) {
                auto &from = line == "undo" ? past : future;
                auto &to = line == "undo" ? future : past;
                check(!from.empty(), "No " + line + " in this patch");
                to.push_back(std::move(s));
                s = std::move(from.back());
                from.pop_back();
            } else if (patch) {
                auto before = s;
                sceneCommand(s, line);
                if (s != before) {
                    if (past.size() >= 128)
                        past.erase(past.begin());
                    past.push_back(std::move(before));
                    future.clear();
                }
            } else
                sceneCommand(s, line);
        } catch (const std::exception &e) {
            throw std::runtime_error("Line " + std::to_string(row) + " / " + e.what());
        }
    }
    check(end && count >= 2, "Incomplete scene or patch. Expected scene.end");
    s.resolve();
    if (patch)
        base.enforce(s);
    return s;
}
struct Editor {
    Scene current = Scene::meridian();
    vector<Scene> undo, redo;
    uint64_t revision = 1;
    static void push(vector<Scene> &v, const Scene &s) {
        if (v.size() >= 128)
            v.erase(v.begin());
        v.push_back(s);
    }
    void commit(Scene next, bool record = true) {
        if (current == next)
            return;
        if (record) {
            push(undo, current);
            redo.clear();
        }
        if (next.nodes != current.nodes || next.protectedIds != current.protectedIds)
            revision++;
        current = std::move(next);
    }
    // The view is not part of the renderer's entity revision. Only the first
    // actual change in a gesture needs to copy the scene into history.
    void changeCamera(const State &next, bool record) {
        if (next == current.camera)
            return;
        if (record) {
            push(undo, current);
            redo.clear();
        }
        current.camera = next;
    }
    void apply(const string &line, bool record = true) {
        if (line == "undo" || line == "redo") {
            auto &from = line == "undo" ? undo : redo;
            auto &to = line == "undo" ? redo : undo;
            check(!from.empty(), "No " + line + " available");
            push(to, current);
            commit(std::move(from.back()), false);
            from.pop_back();
            return;
        }
        if (!record && !line.starts_with("entity.") && !line.starts_with("selection.")) {
            Session s;
            s.current = current.camera;
            s.apply(line, false);
            current.camera = s.current;
            return;
        }
        auto next = current;
        sceneCommand(next, line);
        commit(std::move(next), record);
    }
    void patch(const string &commands) {
        commit(parseScene("DPATCH 1\n" + commands + "\nscene.end\n", current, true));
    }
    void read(const string &text) {
        if (text.starts_with("DVIEW ")) {
            Session view;
            view.run(text);
            auto next = current;
            next.camera = view.current;
            commit(std::move(next));
        } else
            commit(parseScene(text, current, text.starts_with("DPATCH ")));
    }
};
} // namespace view
