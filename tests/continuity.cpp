#include "../studio/vault.hpp"
#include <iostream>
using namespace vault;
template <class F> void refuse(F run, string reason) {
    try {
        run();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Expected refusal / " + reason);
}
int main(int argc, char **argv) try {
    ensure(argc == 3, "Suite and temp directory required");
    string mode = argv[1];
    auto root = fs::temp_directory_path() / ("Vault space " + token());
    auto d = root / "Studio 0.3" / "local", src = d / "source", tasks = d / "tasks",
         p = root / "My project";
    fs::create_directories(src);
    fs::create_directories(tasks);
    gitAt(src, {"init", "-q", "--initial-branch=main"});
    gitAt(src, {"config", "core.autocrlf", "false"});
    put(src / "file", "base\n");
    gitAt(src, {"add", "file"});
    auto commit = [&](path repo, string title) {
        gitAt(repo, {"-c", "user.name=Test", "-c", "user.email=test@localhost", "-c",
                     "commit.gpgsign=false", "commit", "-am", title});
        return gitAt(repo, {"rev-parse", "HEAD"});
    };
    auto initial = commit(src, "initial");
    string key = "20261215-200123-111";
    auto a = tasks / key;
    gitAt(src, {"worktree", "add", "-b", "task/" + key, utf(a), initial});
    put(a / "file", "Closing soon\n");
    auto rev = commit(a, "Mission 002");
    put(d / "accepted", rev);
    put(d / "good", initial);
    put(d / "task", key);
    put(d / "mission", key);
    auto m = d / "missions" / key;
    fs::create_directories(m);
    mission::State state{initial, rev, mission::Step::accepted};
    put(m / "state", state.encode());
    put(m / "activity.log", "approved locally");
    auto dirty = tasks / "extra";
    gitAt(src, {"worktree", "add", "--detach", utf(dirty), rev});
    put(dirty / "file", "staged\n");
    gitAt(dirty, {"add", "file"});
    put(dirty / "file", "unstaged\n");
    put(dirty / "texture.bin", string("X\0Y", 3));
    put(dirty / ".gitignore", "cache/\n");
    fs::create_directory(dirty / "cache");
    put(dirty / "cache" / "keep", "ignored");
    auto original = scan(d);
    if (mode == "errors") {
        put(d / "accepted", initial);
        refuse([&] { migrate(d, p, initial); }, "different accepted pointer");
        ensure(!fs::exists(p), "Invalid project promoted");
        put(d / "accepted", rev);
        fs::create_directories(d / "runs" / "invalid");
        put(d / "runs/invalid/run.json", "{}");
        refuse([&] { migrate(d, p, initial); }, "bad evidence");
        fs::remove_all(d / "runs");
        refuse([&] { migrate(d, d / "nested", initial); }, "overlap");
        ensure(!safe("../x") && !safe("C:/foo") && !safe("a/../x") && !safe("a/b.") &&
                   !safe("a/b:stream"),
               "unsafe paths");
        refuse(
            [&] {
                migrate(d, p, initial, [&](string msg) {
                    if (msg.starts_with("Checking"))
                        throw std::runtime_error("simulated power loss");
                });
            },
            "interrupted restore");
        ensure(!fs::exists(p) && scan(d) == original, "source changed after failure");
    }
    migrate(d, p, initial);
    ensure(scan(d) == original, "Source changed");
    auto history = list(p);
    ensure(history.size() == 1, "Missing protected snapshot");
    auto orig = history.front();
    fs::rename(d.parent_path(), root / "inaccessible");
    checkProject(p);
    if (mode == "move") {
        auto publish = root / "Moved again";
        fs::rename(p, publish);
        p = publish;
        checkProject(p);
        auto restored = p / "local" / "tasks" / "extra";
        ensure(gitAt(restored, {"show", ":file"}) == "staged", "lost index");
        ensure(get(restored / "file") == "unstaged\n" &&
                   get(restored / "texture.bin") == string("X\0Y", 3) &&
                   get(restored / "cache/keep") == "ignored",
               "working tree loss");
        ensure(base(p / "local") == rev && get(p / "local" / "good") == initial, "decision changed");
        auto next = p / "local/tasks/next";
        gitAt(p / "local/source",
              {"worktree", "add", "--relative-paths", "-b", "task/next", utf(next), base(p / "local")});
        ensure(gitAt(next, {"rev-parse", "HEAD"}) == rev && get(next / "file") == "Closing soon\n",
               "wrong parent");
        ensure(get(p / "local/missions" / key / "activity.log") == "approved locally", "lost log");
        checkProject(p);
        auto fork = root / "Restored";
        recover(list(p).front(), fork, initial);
        checkProject(fork);
        ensure(Settings::load(p).uuid != Settings::load(fork).uuid, "duplicate project ID");
        refuse([&] { recover(list(p).front(), fork, initial); }, "duplicate restore");
        put(fork / "project.dls", "PROJECT99");
        refuse([&] { checkProject(fork); }, "schema version");
    } else if (mode == "errors") {
        auto info = Snapshot::load(orig);
        auto blob = orig / "files" / info.files.at("accepted").digest;
        put(blob, "corrupt");
        refuse([&] { recover(orig, root / "Bad", initial); }, "damaged object");
        ensure(!fs::exists(root / "Bad"), "partial restore published");
        put(orig / "manifest", "bad");
        refuse([&] { Snapshot::load(orig); }, "bad manifest");
        Lock lock(p / "lock");
        refuse([&] { Lock another(p / "lock"); }, "parallel access");
        put(p / "local/accepted", string(40, 'a'));
        refuse([&] { checkProject(p); }, "unknown accepted object");
    } else if (mode == "decision" || mode == "quality") {
        auto local = p / "local";
        auto dir = local / "missions" / key;
        put(local / "accepted", initial);
        auto waiting = state;
        waiting.step = mission::Step::ready;
        put(dir / "state", waiting.encode());
        auto b = local / "builds" / key, r = local / "runs" / key;
        fs::create_directories(b);
        fs::create_directories(r);
        put(b / "commit", rev);
        put(b / "Switchyard.exe", "example");
        put(r / "run.json", "test receipt");
        put(dir / "changes.diff", "diff");
        put(dir / "evidence.txt", "evidence");
        put(dir / "verified.txt", rev + "\n" + key + "\n" + key + "\n" + sha(b / "Switchyard.exe") +
                                      "\n" + sha(r / "run.json") + "\n" + sha(dir / "changes.diff") +
                                      "\n" + sha(dir / "evidence.txt"));
        if (mode == "quality") {
            auto q = local / "quality" / key;
            fs::create_directories(q);
            put(q / "report.txt", "tested");
            put(q / "revision", rev);
            put(q / "verdict", "PASS");
            put(dir / "qa-v1", "test");
            put(dir / "qa-run", key);
            put(dir / "qa-files", evidenceSeal(q));
            put(dir / "qa-checks", "CHECK reverse warning 0\n");
            put(dir / "feedback.txt", "Reviewed\nPASS");
            put(dir / "verified.txt", get(dir / "verified.txt") + "\nQA1 " + key + " " +
                                          sha(dir / "qa-files") + " " + sha(dir / "qa-checks"));
            put(dir / "qa-review",
                rev + " " + sha(dir / "verified.txt") + " " + sha(dir / "feedback.txt"));
            put(q / "report.txt", "tampered");
            refuse([&] { beginDecision(local, key, key, key, state); }, "changed report");
            put(q / "report.txt", "tested");
            put(dir / "feedback.txt", "REQUEST CHANGES");
            refuse([&] { beginDecision(local, key, key, key, state); }, "changed review");
            put(dir / "feedback.txt", "Reviewed\nPASS");
        }
        beginDecision(local, key, key, key, state);
        put(local / "active", key);
        put(dir / "changes.diff", "modified");
        refuse([&] { finishDecision(local); }, "modified review");
        ensure(base(local) == initial, "premature approval");
        put(dir / "changes.diff", "diff");
        finishDecision(local);
        finishDecision(local);
        ensure(base(local) == rev && get(local / "good") == rev && fs::exists(p / "backup-required") &&
                   !fs::exists(local / "accepting"),
               "journal recovery");
        if (mode == "quality") {
            ensure(inherited(local) == "CHECK reverse warning 0\n", "Approved test not inherited.");
            put(dir / "qa-checks", "CHECK reverse warning 1\n");
            refuse([&] { inherited(local); }, "weakened accepted test");
            put(dir / "qa-checks", "CHECK reverse warning 0\n");
            fs::remove(local / "decisions" / (key + ".txt"));
            refuse([&] { inherited(local); }, "missing approval record");
        }
    } else if (mode == "create") {
        auto bundle = root / "template.bundle";
        gitAt(p / "local" / "source", {"bundle", "create", utf(bundle), "--all"});
        auto freshProject = root / "Studio project";
        create(bundle, freshProject, initial);
        checkProject(freshProject);
        ensure(base(freshProject / "local") == initial && list(freshProject).size() == 1,
               "fresh baseline");
        ensure(backup(freshProject, "accepted"), "backup");
    } else if (mode == "policy") {
        auto config = Settings::load(p);
        config.keep = 2;
        config.save(p);
        put(p / "backup-time", "0");
        ensure(due(p, 1) && !due(p, 0), "schedule");
        backup(p, "daily");
        backup(p, "daily");
        ensure(!due(p, 24) && list(p).size() == 2 && fs::exists(orig), "retention");
        ensure(backup(p, "milestone", true), "room for two protected snapshots");
        ensure(backup(p, "upgrade", true) == false, "soft cap notification");
        ensure(fs::exists(orig / "protected") && list(p).size() == 3, "protected snapshot loss");
    } else
        throw std::runtime_error("unknown suite");
#ifdef _WIN32
    // Git may leave read-only object files in the disposable fixture.
    for (auto &entry : fs::recursive_directory_iterator(root))
        if (entry.is_regular_file())
            SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
#endif
    fs::remove_all(root);
    std::cout << "Continuity " << mode << " passed\n";
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
