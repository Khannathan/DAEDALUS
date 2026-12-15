#include "../studio/mission.hpp"
#include <iostream>
#include <fstream>
#include <filesystem>
using namespace mission;
void expect(bool yes, const char *why) {
    if (!yes)
        throw std::runtime_error(why);
}
template <class F> void mustFail(F f) {
    try {
        f();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Expected failure");
}
const string base(40, 'a');
const string patch = "FILE samples/switchyard/main.cpp\n<<<\nold\n===\nnew\n>>>\n";
struct Fake {
    string goal = "HUD", msg, head = base;
    Sources src = {{allowed[0], "one\nold\ntwo\n"}};
    int commits = 0, checks = 0, attempts = 0, reviews = 0, rejects = 0;
    bool badBuild = false, limitA = false, limitR = false, badReply = false, invalid = false,
         dirty = false;
    std::vector<bool> writers, readers;
    void check(const State &s) { expect(!dirty && s.tip == head, "checkout mismatch"); }
    void save(const State &s) { expect(s.encode() == State::decode(s.encode()).encode(), "round trip"); }
    Sources sources() { return src; }
    string feedback() { return msg; }
    void feedback(string text) { msg = text; }
    void note(string) {}
    string ask(const State &s, bool author, string prompt) {
        expect(prompt.find("HUD") != string::npos, "goal");
        if (author) {
            ++attempts;
            if (limitA) {
                limitA = false;
                throw LimitReached("test");
            }
            writers.push_back(s.codex);
            if (invalid)
                return "I made some edits";
            if (commits)
                return "FILE samples/switchyard/main.cpp\n<<<\nnew\n===\nfixed\n>>>\n";
            return patch;
        }
        if (limitR)
            throw LimitReached("limit");
        expect(prompt.find(head) != string::npos, "review stale");
        readers.push_back(!s.codex);
        ++reviews;
        if (badReply)
            return "possibly PASS...";
        return reviews <= rejects ? "test failed\nREQUEST CHANGES"
                                  : "evidence\nPASS WITH RECOMMENDATIONS";
    }
    string commit(const State &, const Sources &before, const Sources &after) {
        expect(before == src, "stale edit");
        src = after;
        return head = string(40, char('b' + commits++));
    }
    string verify(const State &s) {
        check(s);
        ++checks;
        return checks == 1 && badBuild ? "failure" : "";
    }
    string evidence(const State &) { return head; }
};
int main(int argc, char **argv) try {
    if (argc == 4 && string(argv[1]) == "rehearse") {
        std::ifstream src(argv[2], std::ios::binary);
        string input((std::istreambuf_iterator<char>(src)), {});
        auto out = applyEdits({{allowed[0], lf(input)}, {"QA",""}}, rehearsalEdit());
        std::ofstream file(argv[3], std::ios::binary);
        file << out.at(allowed[0]);
        return file.good() ? 0 : 1;
    }
    string suite = argc > 1 ? argv[1] : "all";
    if (suite == "edits" || suite == "all") {
        const Sources src{{allowed[0], "one\nold\ntwo\n"}};
        expect(applyEdits(src, patch).at(allowed[0]) == "one\nnew\ntwo\n", "edit");
        expect(lf("a\r\nb") == "a\nb", "Windows source");
        mustFail([&] { applyEdits(src, patch + "comment"); });
        mustFail([&] { applyEdits(src, patch + patch); });
        mustFail([&] { applyEdits({{allowed[0], "prefixold\n"}}, patch); });
        mustFail([&] { applyEdits(src, "FILE ../secret\n<<<\nold\n===\nnew\n>>>"); });
        mustFail([&] { applyEdits({{allowed[0], "old\nold\n"}}, patch); });
        mustFail([&] { applyEdits(src, string(65537, 'a')); });
        expect(verdict("Not a PASS\r\nREQUEST CHANGES\r\n") == "REQUEST CHANGES", "strict");
        mustFail([] { verdict("PASS maybe"); });
        expect(authenticated(true, "Logged in using ChatGPT\n") &&
                   !authenticated(true, "Logged in using an API key"),
               "ChatGPT only");
        expect(authenticated(false, R"({"loggedIn": true,"authMethod": "claude.ai"})") &&
                   !authenticated(false, R"({"loggedIn":true,"authMethod":"api_key"})"),
               "Claude only");
        expect(quota("Usage limit reached") && !quota("syntax error"), "detect limits");
    }
    if (suite == "flow" || suite == "all") {
        State s{base, base};
        Fake f;
        f.rejects = 1;
        drive(s, f);
        expect(s.step == Step::ready && s.repairs == 1 && f.commits == 2 && f.reviews == 2 &&
                   f.checks == 2,
               "review retry");
        mustFail([&] { s.approve(base, true, true); });
        mustFail([&] { s.approve(s.tip, false, true); });
        mustFail([&] { s.approve(s.tip, true, false); });
        s.demo = true;
        mustFail([&] { s.approve(s.tip, true, true); });
        s.demo = false;
        s.approve(s.tip, true, true);
        expect(s.step == Step::accepted, "approved");
        History history;
        record(history, s, f.goal);
        expect(!history.pick(Route::alternate, "HUD") && history.pick(Route::proven, "HUD") &&
                   !history.pick(Route::proven, "physics"),
               "routing");
        State t{base, base};
        Fake compile;
        compile.badBuild = true;
        drive(t, compile);
        expect(compile.checks == 2 && compile.reviews == 1 && t.step == Step::ready, "build repair");
        State bad{base, base};
        Fake x;
        x.invalid = true;
        drive(bad, x);
        expect(x.attempts == 4 && x.commits == 0 && bad.step == Step::blocked, "cap");
        Fake z;
        z.dirty = true;
        State stop{base, base};
        mustFail([&] { drive(stop, z); });
        expect(z.attempts == 0, "no overwrite");
        mustFail([] { State::decode("MC1 malformed"); });
        Fake malformed;
        malformed.badReply = true;
        mustFail([&] { drive(stop, malformed); });
        expect(stop.step == Step::review, "fail closed");
    }
    if (suite == "limits" || suite == "all") {
        State s{base, base};
        Fake f;
        f.limitA = true;
        f.limitR = true;
        mustFail([&] { drive(s, f); });
        expect(s.step == Step::review && !s.codex && s.switched && !s.transfer(), "no self review");
        auto copy = State::decode(s.encode());
        f.limitR = false;
        drive(copy, f);
        expect(copy.step == Step::ready && f.commits == 1 && f.readers[0] != f.writers[0],
               "resume review");
        State pause{base, base};
        pause.limits = Limits::pause;
        Fake waiting;
        waiting.limitA = true;
        mustFail([&] { drive(pause, waiting); });
        expect(!pause.switched && waiting.commits == 0, "pause policy");
        State afterEdit{base, string(40, 'b')};
        expect(!afterEdit.transfer(), "no double authorship");
    }
    std::cout << "Mission checks passed / " << suite << "\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
