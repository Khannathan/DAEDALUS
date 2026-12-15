#pragma once
#include "mission.hpp"
#include "desk.hpp"
#include "quality.hpp"
#include <functional>
#include <mutex>

namespace control {
using namespace desk;
using namespace mission;
using workspace::narrow;
using workspace::unicode;

inline void require(bool ok, const wchar_t *why) {
    if (!ok)
        throw Stop{why};
}
inline fs::path missions() {
    return local() / "missions";
}
inline fs::path folder(const string &id) {
    require(valid(id), L"Invalid mission ID.");
    auto path = missions() / id;
    plain(path);
    return path;
}
inline string checkpoint(const fs::path &folder) {
    return read(folder / "state");
}
inline History history() {
    History h;
    plain(missions());
    if (fs::exists(missions()))
        for (auto &entry : fs::directory_iterator(missions())) {
            auto key = entry.path().filename().string();
            if (!valid(key))
                continue;
            auto dir = folder(key);
            auto data = checkpoint(dir);
            if (!data.empty())
                record(h, State::decode(data), read(dir / "goal.txt"));
        }
    return h;
}
inline string clipped(string text, size_t count = 5000) {
    if (text.size() > count)
        text = text.substr(0, count / 2) + "\n...\n" + text.substr(text.size() - count / 2);
    return text;
}
inline void checkRoutes() {
    for (auto key : {L"OPENAI_API_KEY", L"OPENAI_BASE_URL", L"CODEX_API_KEY", L"ANTHROPIC_API_KEY",
                     L"ANTHROPIC_AUTH_TOKEN", L"ANTHROPIC_BASE_URL", L"CLAUDE_CODE_OAUTH_TOKEN",
                     L"CLAUDE_CODE_USE_BEDROCK", L"CLAUDE_CODE_USE_VERTEX", L"CLAUDE_CODE_USE_FOUNDRY"})
        require(!GetEnvironmentVariableW(key, nullptr, 0),
                L"API or routing override detected. Check client settings first.");
}
struct Runner {
    string key, goal;
    fs::path dir, tree;
    std::function<void(string)> publish;
    void attach(const string &name) {
        key = name;
        dir = folder(key);
        tree = local() / "tasks" / key;
        plain(tree);
        goal = read(dir / "goal.txt");
        require(!trim(goal).empty(), L"Missing objective.");
    }
    void note(string msg) {
        auto line = id().substr(9, 6) + "   " + msg + "\r\n";
        auto file = dir / "activity.log";
        plain(file);
        std::ofstream log(file, std::ios::app | std::ios::binary);
        log << line;
        log.close();
        publish(line);
    }
    void save(const State &s) {
        if (s.step == Step::ready && valid(read(dir / "qa-run"))) {
            auto verdict = mission::verdict(feedback());
            require(verdict != "REQUEST CHANGES", L"Independent review did not pass.");
            write(dir / "qa-review",
                  s.tip + " " + digest(dir / "verified.txt") + " " + digest(dir / "feedback.txt"));
        }
        write(dir / "state", s.encode());
    }
    void check(const State &s) {
        if (cancel)
            throw Stop{L"Stopped at a checkpoint."};
        require(git(tree, L"rev-parse HEAD") == s.tip &&
                    git(tree, L"branch --show-current") == "task/" + key &&
                    git(tree, L"status --porcelain").empty(),
                L"Branch or source changed. Inspect the task folder. No automatic overwrite.");
    }
    State create(string objective, Route route, int budget, Limits limits, bool demo) {
        auto base = baseline();
        auto h = history();
        auto name = newTask(false, false);
        auto d = folder(name);
        fs::create_directories(d);
        write(d / "goal.txt", objective);
        write(d / "qa-v1", DAEDALUS_REV);
        attach(name);
        State s{base, base, Step::author, 0, budget, limits, h.pick(route, goal), demo};
        save(s);
        write(local() / "mission", key);
        note((demo ? "Rehearsal / no AI"
                   : "Live / " + provider(s.codex) + " writes, " + provider(!s.codex) + " reviews") +
             " / base " + base.substr(0, 9));
        return s;
    }
    Sources sources() {
        Sources src{{"QA", ""}};
        for (auto &name : allowed) {
            auto file = tree / name;
            plain(file);
            require(fs::is_regular_file(file) && fs::file_size(file) < 131073 &&
                        fs::hard_link_count(file) == 1,
                    L"Unexpected source file size or link.");
            src[name] = lf(read(file));
        }
        return src;
    }
    string feedback() { return read(dir / "feedback.txt"); }
    void feedback(string msg) {
        write(dir / "feedback.txt", clipped(msg));
        note(clipped(msg, 850));
    }
    string ask(const State &s, bool author, const string &prompt) {
        bool codex = author ? s.codex : !s.codex;
        auto tag = id() + (author ? "-author" : "-review");
        auto input = dir / (tag + ".prompt.txt"), out = dir / (tag + ".reply.txt"),
             err = dir / (tag + ".log");
        if (s.demo) {
            note(author ? "Rehearsal / applying a scripted HUD edit"
                        : "Rehearsal / scripted decision, no independent review");
            if (!author)
                return "Simulated review only. This revision cannot be accepted.\nPASS";
            return rehearsalEdit();
        }
        checkRoutes();
        auto exe = workspace::client(codex);
        require(!exe.empty(),
                codex ? L"Codex is missing from PATH." : L"Claude Code is missing from PATH.");
        auto auth = dir / "login.tmp";
        note(provider(codex) + " / checking local sign-in");
        try {
            exec(exe, codex ? L"login status" : L"auth status", tree, 40, auth);
            auto ok = authenticated(codex, read(auth));
            fs::remove(auth);
            require(
                ok,
                L"Expected ChatGPT or Claude.ai sign-in. Verify login status in the official client.");
        } catch (...) {
            std::error_code ec;
            fs::remove(auth, ec);
            throw Stop{
                L"Cannot verify subscription login. Check codex login status or claude auth status."};
        }
        note(provider(codex) + (author ? " / drafting edits" : " / reviewing source and evidence"));
        write(input, prompt);
        // Untrusted text goes through stdin, never a command interpreter or argv.
        auto args =
            codex ? L"exec --ephemeral --sandbox read-only -"
                  : L"-p --output-format text --tools \"\" --strict-mcp-config --no-session-persistence";
        try {
            exec(exe, args, tree, 900, out, input, err);
        } catch (const Stop &) {
            if (!cancel && quota(read(out) + "\n" + read(err)))
                throw LimitReached("Usage limit. Resume when the required client is available.");
            throw Stop{cancel ? L"Stopped by director."
                              : L"Client failed. Inspect the latest reply and log in Mission files."};
        }
        auto reply = read(out);
        require(!trim(reply).empty(), L"Empty response. Inspect the client log.");
        if (quota(reply) && reply.find("FILE ") == string::npos && reply.find("PASS") == string::npos &&
            reply.find("REQUEST CHANGES") == string::npos)
            throw LimitReached("Usage limit. Resume after renewal.");
        return reply;
    }
    string commit(const State &s, const Sources &old, const Sources &next) {
        require(old == sources(), L"Source changed while drafting.");
        wstring paths;
        for (auto &[file, text] : next)
            if (file != "QA" && old.at(file) != text)
                paths += L" " + wide(file);
        note("Saving local candidate / round " + std::to_string(s.repairs + 1));
        for (auto &[file, text] : next)
            if (file != "QA" && old.at(file) != text)
                write(tree / file, text);
        git(tree, L"-c user.name=DAEDALUS -c user.email=studio@localhost -c commit.gpgsign=false commit "
                  L"--only -m \"Switchyard mission " +
                      wide(key) + L" round " + std::to_wstring(s.repairs + 1) + L"\" --" + paths);
        auto sha = git(tree, L"rev-parse HEAD");
        write(dir / "qa-checks", next.at("QA"));
        write(dir / "qa-v1", DAEDALUS_REV);
        write(dir / "qa-run", "");
        note("Candidate " + sha.substr(0, 10) + " / " + narrow(paths));
        return sha;
    }
    string verify(const State &s, bool recovery = false, bool solo = false) {
        auto started = GetTickCount64();
        if (!recovery) {
            lab::compareAllowed(tree, s.base, s.tip);
            if (!solo && !fs::exists(dir / "qa-checks"))
                return "Add a test with a CHECK line before your FILE edits.";
        }
        auto bname = id();
        auto b = local() / "builds" / bname;
        plain(b);
        fs::create_directories(b);
        auto cmake = tool(L"cmake.exe"), ctest = tool(L"ctest.exe");
        auto logs = dir / ("round-" + std::to_string(s.repairs + 1) + "-" + bname);
        fs::create_directories(logs);
        note("Configuring Release / " + s.tip.substr(0, 10));
        exec(cmake, L"-S " + quote(tree) + L" -B " + quote(b) + L" -DCMAKE_BUILD_TYPE=Release", tree,
             150, logs / "configure.log");
        auto log = logs / "build.log";
        try {
            note("Building Switchyard and test targets");
            exec(cmake, L"--build " + quote(b) + L" --config Release --parallel 4", tree, 600, log);
            note("Running CTest / simulation, evidence, index and mission checks");
            log = logs / "tests.log";
            exec(ctest, L"--test-dir " + quote(b) + L" -C Release --output-on-failure --no-tests=error",
                 tree, 240, log);
        } catch (const Stop &e) {
            if (cancel || narrow(e.why).find(" failed (") == string::npos)
                throw;
            return "Build or test failure. Repair this candidate.\n" + clipped(read(log));
        }
        check(s);
        auto bin = b / "Switchyard.exe";
        note("Verifying the reference fault and candidate at 30, 60 and 120 FPS");
        auto test = run(bin, s.tip);
        auto d = local() / "runs" / test;
        auto after = report::Score::read(d / "after");
        if (!after.pass())
            return "Replay failed.\n" + read(d / "after/results.tsv");
        require(digest(bin) == digest(d / "candidate.exe"), L"Candidate changed during verification.");
        write(b / "commit", s.tip);

        if (recovery) {
            check(s);
            write(local() / "active", bname);
            write(local() / "accepted-build", bname);
            write(local() / "last", test);
            write(dir / "restore-status.txt", "Passed " + s.tip + " / run " + test);
            return {};
        }
        lab::Audit qa;
        try {
            qa = lab::measure(s, tree, dir, b, test, clipped(read(log), 2400),
                              read(d / "after/results.tsv"), solo ? "" : read(dir / "qa-checks"), solo,
                              publish, started);
        } catch (const Stop &e) {
            if (cancel || narrow(e.why).find(" failed (") == string::npos)
                throw;
            auto log = b / "test-probe" / "probe.log";
            if (!fs::exists(log))
                log = b / "test-probe" / "compile.log";
            return "QA capture failed. " + narrow(e.why) + "\n" + clipped(read(log), 1500);
        }
        check(s);
        if (!qa.pass())
            return qa.report;
        if (solo)
            return {};
        auto diff =
            git(tree, L"diff --no-color --no-ext-diff " + wide(s.base) + L" HEAD -- samples/switchyard");
        require(!trim(diff).empty(), L"No cumulative change to review.");
        write(dir / "changes.diff", diff);
        write(dir / "evidence.txt", s.base + " -> " + s.tip + "\n" + qa.report + "\nProposed tests\n" +
                                        read(dir / "qa-checks"));
        write(dir / "verified.txt", s.tip + "\n" + bname + "\n" + test + "\n" + digest(bin) + "\n" +
                                        digest(d / "run.json") + "\n" + digest(dir / "changes.diff") +
                                        "\n" + digest(dir / "evidence.txt") + "\nQA1 " + qa.id + " " +
                                        digest(dir / "qa-files") + " " + digest(dir / "qa-checks"));
        note("CTest and replay passed / " + test);
        return {};
    }
    string evidence(const State &s) {
        lab::compareAllowed(tree, s.base, s.tip);
        vault::qualityProof(local(), dir, s.tip);
        auto txt = read(dir / "evidence.txt");
        require(txt.starts_with(s.base + " -> " + s.tip), L"Review needs new test evidence.");
        auto diff = read(dir / "changes.diff");
        require(!diff.empty() && diff == git(tree, L"diff --no-color --no-ext-diff " + wide(s.base) +
                                                       L" HEAD -- samples/switchyard"),
                L"Review patch changed. Inspect the mission folder.");
        return txt + "\nCumulative patch\n" + diff;
    }
    void release(State &s, bool approve) {
        check(s);
        require(s.step == Step::ready, L"Review pending.");
        lab::compareAllowed(tree, s.base, s.tip);
        auto qa = vault::qualityProof(local(), dir, s.tip);
        if (approve)
            require(!qa.empty(), L"Pre-QA candidate. Rebuild through Request changes, or review it in "
                                 L"its original Studio version.");
        if (!qa.empty()) {
            vault::reviewProof(dir, s.tip);
            auto q = lab::folder(read(dir / "qa-run"));
            require(vault::inherited(local()) == read(q / "protected.txt") &&
                        read(dir / "qa-checks") == read(q / "proposed.txt"),
                    L"QA rules changed. Rebuild the candidate.");
        }
        std::istringstream file(read(dir / "verified.txt"));
        string rev, buildId, runId, sha, manifestHash, diffHash, proofHash;
        file >> rev >> buildId >> runId >> sha >> manifestHash >> diffHash >> proofHash;
        require(rev == s.tip && valid(buildId) && valid(runId), L"Missing evidence.");
        auto bin = local() / "builds" / buildId / "Switchyard.exe";
        auto proof = local() / "runs" / runId;
        plain(bin);
        plain(proof);
        require(digest(proof / "run.json") == manifestHash && digest(dir / "changes.diff") == diffHash &&
                    digest(dir / "evidence.txt") == proofHash,
                L"Evidence or patch changed. Cannot approve.");
        auto manifest = read(proof / "run.json");
        for (const auto &file :
             {"after/results.tsv", "before/results.tsv", "after/events.csv", "before/events.csv",
              "after/gate.bmp", "before/gate.bmp", "route.txt", "fixture.exe", "candidate.exe"}) {
            plain(proof / file);
            require(manifest.find("\"" + string(file) + "\":\"" + digest(proof / file) + "\"") !=
                        string::npos,
                    L"Recorded evidence changed. Cannot approve.");
        }
        require(read(bin.parent_path() / "commit") == rev && digest(bin) == sha &&
                    digest(proof / "candidate.exe") == sha &&
                    report::Score::read(proof / "after").pass(),
                L"Build no longer matches its verified revision.");
        if (approve) {
            require(baseline() == s.base, L"The accepted base changed. Start a fresh mission.");
            s.approve(rev, true, true);
            vault::beginDecision(local(), key, buildId, runId, s);
            vault::finishDecision(local());
            note("Accepted locally / " + rev.substr(0, 10));
            note("Creating verified acceptance backup");
            try {
                vault::settleBackup(project);
                note("Backup verified");
            } catch (const std::exception &e) {
                note("Accepted. Backup needs attention / " + string(e.what()));
                throw Stop{L"Accepted locally. The automatic backup needs attention. Check available "
                           L"space and reopen Studio to retry."};
            }
        } else {
            require(reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", bin.c_str(), nullptr,
                                                            bin.parent_path().c_str(), SW_SHOW)) > 32,
                    L"Cannot start playtest.");
        }
    }
};
inline void auditAccepted() {
    auto name = newTask(false, false);
    Runner r;
    r.key = name;
    r.tree = local() / "tasks" / name;
    r.dir = local() / "verification" / name;
    fs::create_directories(r.dir);
    r.publish = [](string) {};
    auto rev = baseline();
    State s{rev, rev, Step::build};
    r.check(s);
    auto old = read(local() / "last-qa");
    auto issue = r.verify(s, false, true);
    if (!issue.empty() && old == read(local() / "last-qa"))
        throw Stop{L"Build or QA failed. See local/verification. " + unicode(issue.substr(0, 400))};
}
} // namespace control
