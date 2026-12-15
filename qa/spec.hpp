#pragma once
#include <algorithm>
#include <array>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace quality {
using std::string;
using std::vector;
inline void need(bool ok, const string &message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Scene {
    const char *name;
    int ticks;
    bool warning;
};
inline constexpr Scene scenes[] = {
    {"opened", 360, false}, {"before", 121, false}, {"onset", 120, true},   {"last", 1, true},
    {"closed", 0, false},   {"crossed", 80, false}, {"reverse", 60, false}, {"rearmed", 120, true},
    {"paused", 120, true},  {"reset", 0, false},    {"fixture", 0, false}};
inline string key(const Scene &s, int camera) {
    return string(s.name) + (camera ? "-overview" : "-follow");
}
inline string spec() {
    return R"(Add 1 to 6 CHECK lines before FILE blocks. Each is a new measurable assertion. Prefer one that fails on the old game and passes your edit. Never replace or remove existing checks.
Syntax: CHECK scene field expected
Scenes: opened (360 ticks), before (121), onset (120), last (1), closed, crossed (80), reverse (60 after crossing), rearmed (120 on next activation), paused (120), reset. Each runs in both cameras.
Fields: ticks 0..360, pixels 0..170, warning 0/1, paused 0/1, gate 0/1, band mint/amber/red/empty, text or absent followed by an exact complete ASCII HUD label (no quotes). Example: CHECK reverse warning 0
Use a relevant invariant if the new feature is not observable. The fixed suite protects the original countdown and the existing Closing soon behavior.
)";
}
struct Rule {
    string scene, field, value;
    string line() const { return "CHECK " + scene + " " + field + " " + value; }
};
inline vector<Rule> parse(string body, int limit = 6) {
    need(body.size() < 65536, "Test list too long.");
    vector<Rule> result;
    std::istringstream in(body);
    std::set<string> seen;
    string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty())
            continue;
        std::istringstream row(line);
        string tag;
        Rule r;
        row >> tag >> r.scene >> r.field;
        std::getline(row >> std::ws, r.value);
        need(tag == "CHECK" && !r.value.empty() && r.value.size() <= 100 && line == r.line() &&
                 std::all_of(line.begin(), line.end(),
                             [](unsigned char c) { return c >= 32 && c <= 126; }) &&
                 r.value.back() != ' ' &&
                 std::any_of(std::begin(scenes), std::end(scenes) - 1,
                             [&](Scene s) { return s.name == r.scene; }),
             "Invalid CHECK. Use CHECK scene field expected with a supported scene.");
        if (r.field == "text" || r.field == "absent") {
            need(r.value.find_first_of("<>") == string::npos, "Unsupported HUD text.");
        } else if (r.field == "band") {
            need(r.value == "mint" || r.value == "red" || r.value == "amber" || r.value == "empty",
                 "Invalid band.");
        } else {
            int max = r.field == "ticks"                                                   ? 360
                      : r.field == "pixels"                                                ? 170
                      : (r.field == "warning" || r.field == "paused" || r.field == "gate") ? 1
                                                                                           : -1;
            need(max >= 0 && r.value.size() <= 3 &&
                     r.value.find_first_not_of("0123456789") == string::npos &&
                     std::stoi(r.value) <= max && std::to_string(std::stoi(r.value)) == r.value,
                 "Unsupported CHECK field or value.");
        }
        need(seen.insert(r.line()).second && int(result.size()) < limit,
             "Duplicate or excess CHECK lines.");
        result.push_back(r);
    }
    return result;
}
struct FrameInfo {
    string id, band;
    int ticks = 0, pixels = 0, warning = 0, paused = 0, gate = 0, us = 0, valid = 0;
    vector<string> labels;
    string encode() const {
        std::ostringstream s;
        s << id << ' ' << ticks << ' ' << pixels << ' ' << band << ' ' << warning << ' ' << paused << ' '
          << gate << ' ' << us << ' ' << valid;
        for (auto &t : labels)
            s << ' ' << std::quoted(t);
        return s.str() + "\n";
    }
    bool matches(const Rule &r) const {
        if (r.field == "text" || r.field == "absent")
            return (std::find(labels.begin(), labels.end(), r.value) != labels.end()) ==
                   (r.field == "text");
        if (r.field == "band")
            return r.value == band;
        return std::to_string(r.field == "ticks"     ? ticks
                              : r.field == "pixels"  ? pixels
                              : r.field == "gate"    ? gate
                              : r.field == "warning" ? warning
                                                     : paused) == r.value;
    }
};
struct Run {
    vector<FrameInfo> rows;
    int peak = 0;
    static Run decode(const string &data) {
        Run run;
        std::istringstream in(data);
        string line;
        for (auto &s : scenes)
            for (int c : {0, 1}) {
                need(bool(std::getline(in, line)) && line.size() < 16000,
                     "Missing observation " + key(s, c));
                std::istringstream row(line);
                FrameInfo f;
                need(bool(row >> f.id >> f.ticks >> f.pixels >> f.band >> f.warning >> f.paused >>
                          f.gate >> f.us >> f.valid) &&
                         f.id == key(s, c) && f.us >= 0,
                     "Invalid frame record " + key(s, c));
                string label;
                while (row >> std::quoted(label))
                    f.labels.push_back(label);
                need(f.encode() == line + "\n", "Invalid frame details");
                run.rows.push_back(f);
            }
        need(bool(in >> line >> run.peak) && line == "PEAK_KIB" && run.peak >= 0 && !(in >> line),
             "Incomplete capture set.");
        return run;
    }
    bool passes(const Rule &r) const {
        int ok = 0;
        for (const auto &row : rows)
            if (row.id.starts_with(r.scene + "-") && row.matches(r))
                ++ok;
        return ok == 2;
    }
    int median() const {
        vector<int> a;
        for (auto &f : rows)
            a.push_back(f.us);
        std::sort(a.begin(), a.end());
        return a.at(a.size() / 2);
    }
};
inline string band(int ticks) {
    return ticks > 180 ? "mint" : ticks >= 90 ? "amber" : ticks > 0 ? "red" : "empty";
}
inline int width(int ticks) {
    return ticks == 0 ? 0 : std::max(1, (170 * ticks + 180) / 360);
}
struct Result {
    vector<string> failures, notes, tests;
    bool pass() const { return failures.empty(); }
    string summary() const {
        std::ostringstream out;
        out << (pass() ? "PASS" : "FAIL") << "   /   " << failures.size() << " failed checks\n";
        for (auto &t : failures)
            out << "FAIL   " << t << "\n";
        for (auto &t : notes)
            out << "NOTE   " << t << "\n";
        for (auto &t : tests)
            out << t << "\n";
        return out.str();
    }
};
inline Result evaluate(const Run &now, const Run *base, bool warningRequired, const vector<Rule> &kept,
                       const vector<Rule> &added) {
    Result r;
    need(now.rows.size() == std::size(scenes) * 2, "Incomplete scenarios");
    int i = 0;
    for (auto &s : scenes)
        for (int c : {0, 1}) {
            auto &f = now.rows.at(i++);
            bool fixture = string(s.name) == "fixture";
            if (!f.valid || f.ticks != s.ticks || f.pixels != width(s.ticks) ||
                f.band != band(s.ticks) || f.gate != (s.ticks > 0 || fixture) ||
                f.paused != (string(s.name) == "paused"))
                r.failures.push_back(f.id + " / expected " + std::to_string(s.ticks) + " ticks, " +
                                     std::to_string(width(s.ticks)) + " px " + band(s.ticks) +
                                     ". Observed " + std::to_string(f.ticks) + " ticks, " +
                                     std::to_string(f.pixels) + " px " + f.band +
                                     ". Check bar, gate, key state and pixels.");
            if (fixture) {
                if (f.warning)
                    r.notes.push_back(f.id + " / warning at zero in the intentionally faulty 30 FPS "
                                             "clock. Excluded from normal warning verdict.");
            } else if (f.warning != (s.warning && warningRequired))
                r.failures.push_back(f.id + " / Closing soon should be " +
                                     (s.warning && warningRequired ? "visible" : "hidden"));
        }
    for (auto &rule : kept)
        if (!now.passes(rule))
            r.failures.push_back("Protected " + rule.line());
    r.tests.push_back("Protected assertions / " + std::to_string(kept.size()) +
                      " inherited. Both cameras checked.");
    for (auto &rule : added) {
        if (!now.passes(rule))
            r.failures.push_back("Proposed " + rule.line());
        else
            r.tests.push_back((base && !base->passes(rule) ? "FAIL -> PASS   " : "Coverage only   ") +
                              rule.line());
    }
    if (!warningRequired)
        r.notes.push_back("Legacy sample without the warning. Positive warning checks inactive.");
    return r;
}
} // namespace quality
