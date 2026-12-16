#pragma once
#include "state.hpp"
#include <map>
#include <optional>
#include <set>
#include <functional>
namespace view {
constexpr size_t entityLimit = 2048;
constexpr V one{1, 1, 1};
struct Transform {
    V position{}, rotation{}, scale = one;
    bool operator==(const Transform &) const = default;
};
struct Affine {
    V x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, p{};
    V direction(V v) const { return x * v.x + y * v.y + z * v.z; }
    V point(V v) const { return direction(v) + p; }
    Affine child(const Transform &t) const {
        auto f = [&](V a) {
            auto rotate = [](float &i, float &j, float deg) {
                float c = std::cos(rad * deg), s = std::sin(rad * deg), old = i;
                i = c * i - s * j;
                j = s * old + c * j;
            };
            rotate(a.y, a.z, t.rotation.x);
            rotate(a.z, a.x, t.rotation.y);
            rotate(a.x, a.y, t.rotation.z);
            return direction(a);
        };
        return {f({t.scale.x, 0, 0}), f({0, t.scale.y, 0}), f({0, 0, t.scale.z}), point(t.position)};
    }
};
inline string tower(int i) {
    return "tower" + std::to_string(i + 1);
}
inline V signalPosition(int i) {
    float a = 2 * pi * i / 13 + .68f, r = 16 + (i % 3) * 3;
    return {r * std::cos(a), i == 8 ? -4.f : -2.f + (i * 5 % 7) * .71f, r * std::sin(a)};
}
inline const vector<string> &shapes() {
    static const auto list = [] {
        vector<string> v = {"group", "platform", "bridge", "frame",  "rotor",  "dials",
                            "lens",  "coast",    "cube",   "column", "lantern"};
        for (int i = 0; i < 13; i++)
            v.push_back(tower(i));
        return v;
    }();
    return list;
}
inline const vector<string> finishes = {"inherit", "original", "amber", "mint", "violet", "red", "off"};
inline string vec(V v) {
    std::ostringstream o;
    o.imbue(std::locale::classic());
    o << std::setprecision(9) << v.x << " " << v.y << " " << v.z;
    return o.str();
}
inline string jsonVec(V v) {
    auto s = vec(v);
    std::replace(s.begin(), s.end(), ' ', ',');
    return "[" + s + "]";
}
inline string escaped(const string &text) {
    std::ostringstream o;
    o << std::quoted(text);
    return o.str();
}
inline bool validId(const string &id) {
    return !id.empty() && id.size() <= 64 && id != "-" &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-") ==
               string::npos;
}
struct Turntable {
    float degreesPerSecond;
    bool operator==(const Turntable &) const = default;
};
struct Entity {
    string id, parent, shape, name;
    Transform tr;
    bool visible = true;
    string lamps = "inherit";
    float speed = 1;
    std::optional<Turntable> turn;
    bool operator==(const Entity &) const = default;
    string encode() const {
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o << "entity.define " << id << " " << parent << " " << shape << " " << vec(tr.position) << " "
          << vec(tr.rotation) << " " << vec(tr.scale) << " " << visible << " " << lamps << " "
          << std::setprecision(9) << speed << " " << escaped(name);
        if (turn)
            o << "\nentity.turn " << id << " " << turn->degreesPerSecond;
        return o.str();
    }
};
struct Resolved {
    Affine matrix;
    bool visible = true;
    string lamps = "original";
    float speed = 1;
    int depth = 0;
    float stretch = 1, reach = 0, minimum = 1;
};
struct Scene {
    vector<Entity> nodes;
    string selected = "-";
    State camera;
    vector<string> secondary;
    // Director permissions belong to the scene. Human edits still use normal undo.
    std::map<string, bool> protectedIds;
    std::map<string, const Entity *> index() const {
        std::map<string, const Entity *> out;
        for (auto &e : nodes)
            out.emplace(e.id, &e);
        return out;
    }
    vector<string> selection() const {
        if (selected == "-")
            return {};
        auto ids = secondary;
        ids.insert(ids.begin(), selected);
        return ids;
    }
    void select(string id) {
        selected = std::move(id);
        secondary.clear();
    }
    bool chosen(const string &id) const {
        return selected == id || std::find(secondary.begin(), secondary.end(), id) != secondary.end();
    }
    void toggle(const string &id) {
        at(id);
        if (selected == "-")
            select(id);
        else if (selected == id) {
            selected = secondary.empty() ? "-" : secondary.back();
            if (!secondary.empty())
                secondary.pop_back();
        } else if (chosen(id))
            std::erase(secondary, id);
        else
            secondary.push_back(id);
    }
    vector<string> roots() const {
        vector<string> result;
        for (auto &id : selection()) {
            auto p = at(id).parent;
            while (p != "-" && !chosen(p))
                p = at(p).parent;
            if (p == "-")
                result.push_back(id);
        }
        return result;
    }
    bool operator==(const Scene &) const = default;
    static Scene meridian() {
        Scene s;
        auto add = [&](string id, string parent, string shape, string name, V p = V{}) {
            s.nodes.push_back({id, parent, shape, name, {p}});
        };
        add("observatory", "-", "group", "Observatory");
        add("platform", "observatory", "platform", "Main platform");
        add("bridge", "observatory", "bridge", "Approach bridge", {0, 0, 4.5f});
        add("instrument", "observatory", "group", "Orbital instrument", {0, 4.75f, 0});
        add("ring", "instrument", "frame", "Outer ring");
        add("rotor", "instrument", "rotor", "Brass rotor");
        add("dials", "instrument", "dials", "Gyroscope");
        add("lens", "instrument", "lens", "Crystal lens");
        add("signals", "-", "group", "Signal towers");
        for (int i = 0; i < 13; i++)
            add(tower(i), "signals", tower(i), "Signal " + std::to_string(i + 1), signalPosition(i));
        add("coast", "-", "coast", "Coastal range");
        s.selected = "observatory";
        return s;
    }
    bool has(const string &id) const {
        return std::any_of(nodes.begin(), nodes.end(), [&](auto &e) { return id == e.id; });
    }
    Entity &at(const string &id) {
        for (auto &e : nodes)
            if (e.id == id)
                return e;
        throw std::runtime_error("Unknown entity " + id);
    }
    const Entity &at(const string &id) const {
        for (auto &e : nodes)
            if (e.id == id)
                return e;
        throw std::runtime_error("Unknown entity " + id);
    }
    bool below(string id, const string &parent) const {
        for (size_t i = 0; i <= nodes.size() && id != "-"; i++) {
            if (id == parent)
                return true;
            id = at(id).parent;
        }
        return false;
    }
    vector<string> order(const string &parent = "-", const std::set<string> &folded = {}) const {
        std::map<string, vector<const Entity *>> children;
        for (auto &e : nodes)
            children[e.parent].push_back(&e);
        vector<string> ids;
        std::function<void(const string &)> visit = [&](const string &id) {
            if (id != "-")
                ids.push_back(id);
            if (!folded.contains(id))
                for (auto n : children[id])
                    visit(n->id);
        };
        visit(parent);
        return ids;
    }
    bool animated() const {
        return std::any_of(nodes.begin(), nodes.end(), [](auto &e) { return e.turn.has_value(); });
    }
    std::map<string, Resolved> resolve() const {
        check(nodes.size() <= entityLimit, "Scene exceeds 2048 entities");
        auto ids = index();
        check(ids.size() == nodes.size(), "Duplicate ID");
        for (auto &e : nodes) {
            check(validId(e.id), "Invalid or duplicate ID " + e.id);
            check(std::find(shapes().begin(), shapes().end(), e.shape) != shapes().end(),
                  "Unknown mesh " + e.shape);
            check(std::find(finishes.begin(), finishes.end(), e.lamps) != finishes.end(),
                  "Unknown light finish " + e.lamps);
            check(e.name.size() <= 48 && e.name.find_first_not_of(' ') != string::npos,
                  "Name must have 1 to 48 characters");
            auto range = [](V v, float lo, float hi) {
                for (float a : {v.x, v.y, v.z})
                    check(a >= lo && a <= hi, "Transform outside limits");
            };
            range(e.tr.position, -250, 250);
            range(e.tr.rotation, -3600, 3600);
            range(e.tr.scale, .01f, 50);
            if (e.turn)
                check(std::abs(e.turn->degreesPerSecond) <= 360,
                      "Turn rate exceeds 360 degrees per second");
            check(e.speed >= -8 && e.speed <= 8, "Spin must be between -8 and 8");
        }
        for (auto &[id, tree] : protectedIds)
            check(ids.contains(id), "Unknown protected entity " + id);
        check(selected == "-" || ids.contains(selected), "Invalid selection");
        std::set<string> picked{selected};
        for (auto &id : secondary)
            check(selected != "-" && ids.contains(id) && picked.insert(id).second,
                  "Invalid selection set");
        std::map<string, Resolved> result;
        std::set<string> active;
        std::function<Resolved(const string &)> visit = [&](const string &id) -> Resolved {
            if (id == "-")
                return {};
            if (result.contains(id))
                return result.at(id);
            check(active.size() < 24 && active.insert(id).second,
                  "Parent cycle or hierarchy deeper than 24 levels");
            check(ids.contains(id), "Missing parent " + id);
            auto &e = *ids.at(id);
            auto p = visit(e.parent);
            active.erase(id);
            check(p.depth < 24, "Hierarchy deeper than 24 levels");
            // Bound all poses, even when an ancestor rotates under a nonuniform scale.
            auto tr = e.tr;
            float minimum = p.minimum * std::min({tr.scale.x, tr.scale.y, tr.scale.z});
            check(minimum >= .001f, "Combined scale too small");
            float stretch = p.stretch * std::max({tr.scale.x, tr.scale.y, tr.scale.z});
            float reach = p.reach + p.stretch * std::sqrt(dot(tr.position, tr.position));
            check(stretch <= 100 && reach <= 500, "Hierarchy exceeds world scale or reach limits");
            if (e.turn)
                tr.rotation.y += float(std::fmod(double(camera.time) * e.turn->degreesPerSecond, 360.0));
            auto m = p.matrix.child(tr);
            check(std::abs(e.speed * p.speed) <= 64, "Excessive spin");
            return result[id] = {m,
                                 p.visible && e.visible,
                                 e.lamps == "inherit" ? p.lamps : e.lamps,
                                 p.speed * e.speed,
                                 p.depth + 1,
                                 stretch,
                                 reach,
                                 minimum};
        };
        for (auto &e : nodes)
            visit(e.id);
        return result;
    }
    void enforce(const Scene &next) const {
        check(protectedIds == next.protectedIds, "Patch would change protection");
        if (protectedIds.empty())
            return;
        auto before = index(), after = next.index();
        std::set<string> fixed, branches;
        // One top-down traversal even if many nested trees are protected.
        for (auto &id : order()) {
            auto p = before.at(id)->parent;
            if (branches.contains(p) || (protectedIds.contains(id) && protectedIds.at(id))) {
                branches.insert(id);
                fixed.insert(id);
            }
            if (protectedIds.contains(id)) {
                fixed.insert(id);
                while (p != "-" && fixed.insert(p).second)
                    p = before.at(p)->parent;
            }
        }
        for (auto &[id, e] : after)
            if (branches.contains(e->parent))
                check(branches.contains(id), "Protected hierarchy changed / " + e->parent);
        auto ordered = [&](const Scene &scene) {
            auto ids = scene.order();
            std::erase_if(ids, [&](const string &id) { return !branches.contains(id); });
            return ids;
        };
        check(ordered(*this) == ordered(next), "Protected hierarchy changed");
        for (auto &id : fixed)
            check(after.contains(id) && *before.at(id) == *after.at(id),
                  "Protected object or ancestor changed / " + id);
    }
    string rows() const {
        auto lookup = index();
        string text;
        for (auto &id : order())
            text += lookup.at(id)->encode() + "\n";
        for (auto &[id, tree] : protectedIds)
            text += "scene.protect " + id + (tree ? " tree\n" : " object\n");
        return text;
    }
    string fingerprint() const {
        uint64_t hash = 14695981039346656037ull;
        for (unsigned char c : rows())
            hash = (hash ^ c) * 1099511628211ull;
        std::ostringstream s;
        s << std::hex << std::setw(16) << std::setfill('0') << hash;
        return s.str();
    }
    string encode() const {
        string more;
        for (auto &id : secondary)
            more += "selection.add " + id + "\n";
        return "DSCENE 1\nscene.empty\n" + rows() + "entity.select " + selected + "\n" + more +
               camera.encode().substr(8) + "scene.end\n";
    }
    string report() const {
        auto world = resolve();
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o << std::setprecision(9) << R"({"version":1,"revision":)" << escaped(fingerprint())
          << ",\"selected\":" << escaped(selected) << ",\"time\":" << camera.time << ",\"entities\":[";
        bool first = true;
        auto lookup = index();
        for (auto &id : order()) {
            auto &e = *lookup.at(id);
            auto &w = world.at(id);
            if (!first)
                o << ",";
            first = false;
            o << "\n{\"id\":" << escaped(id) << ",\"name\":" << escaped(e.name) << ",\"protected\":"
              << (protectedIds.contains(id) ? (protectedIds.at(id) ? "\"tree\"" : "\"object\"") : "null")
              << ",\"parent\":" << escaped(e.parent) << ",\"mesh\":" << escaped(e.shape)
              << ",\"position\":" << jsonVec(e.tr.position) << ",\"rotation\":" << jsonVec(e.tr.rotation)
              << ",\"scale\":" << jsonVec(e.tr.scale)
              << ",\"visible\":" << (e.visible ? "true" : "false") << ",\"lamps\":" << escaped(e.lamps)
              << ",\"spin\":" << e.speed << ",\"turn\":" << (e.turn ? e.turn->degreesPerSecond : 0)
              << ",\"world\":{\"position\":" << jsonVec(w.matrix.p) << ",\"basis\":["
              << jsonVec(w.matrix.x) << "," << jsonVec(w.matrix.y) << "," << jsonVec(w.matrix.z)
              << "],\"visible\":" << (w.visible ? "true" : "false") << ",\"lamps\":" << escaped(w.lamps)
              << ",\"spin\":" << w.speed << "}}";
        }
        return o.str() + "\n]}\n";
    }
    void clone(const string &source, const string &target) {
        at(source);
        auto ids = order(source);
        check(ids.size() + nodes.size() <= entityLimit, "Too many entities to duplicate");
        for (auto &id : ids) {
            auto item = at(id);
            auto mapped = [&](const string &old) { return old == source ? target : target + "." + old; };
            item.id = mapped(id);
            if (id != source)
                item.parent = mapped(item.parent);
            else
                item.name = item.name.substr(0, 43) + " copy";
            check(validId(item.id) && !has(item.id), "Duplicate or invalid ID " + item.id);
            nodes.push_back(item);
        }
        select(target);
    }
};
} // namespace view
