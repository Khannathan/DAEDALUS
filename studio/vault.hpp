#pragma once
#include "mission.hpp"
#include <filesystem>
#include <fstream>
#include <chrono>
#include <iomanip>
#include <set>
#include <random>
#include <functional>
#include <memory>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/file.h>
#include <fcntl.h>
#endif

namespace vault {
namespace fs = std::filesystem;
using fs::path;
using std::string;
using std::vector;
using u64 = std::uint64_t;
using Progress = std::function<void(string)>;
inline void ensure(bool ok, string why) {
    if (!ok)
        throw std::runtime_error(why);
}
inline string utf(const path &p) {
    auto b = p.generic_u8string();
    return {b.begin(), b.end()};
}
inline path from(const string &s) {
    return path(std::u8string(s.begin(), s.end()));
}
inline string get(const path &p) {
    std::ifstream f(p, std::ios::binary);
    ensure(bool(f), "Cannot read " + utf(p));
    string data{std::istreambuf_iterator<char>(f), {}};
    ensure(!f.bad(), "Read failed");
    return data;
}
inline string optional(const path &p) {
    return fs::exists(p) ? get(p) : "";
}
inline string token() {
    std::random_device r;
    std::ostringstream out;
    for (int i = 0; i < 4; i++)
        out << std::hex << std::setw(8) << std::setfill('0') << r();
    return out.str();
}
inline long long now() {
    return std::chrono::duration_cast<std::chrono::seconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}
inline string stamp() {
    auto n = std::time(nullptr);
    auto t = *std::gmtime(&n);
    std::ostringstream out;
    out << std::put_time(&t, "%Y%m%d-%H%M%S") << "-" << token().substr(0, 8);
    return out.str();
}
inline bool hex(const string &s, size_t len) {
    return s.size() == len && s.find_first_not_of("0123456789abcdef") == string::npos;
}
inline void fileOK(const path &p) {
    auto t = fs::symlink_status(p);
    ensure(fs::is_directory(t) || fs::is_regular_file(t),
           "Links and special files are unsupported: " + utf(p));
#ifdef _WIN32
    auto a = GetFileAttributesW(p.c_str());
    ensure(a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_REPARSE_POINT),
           "Linked or unavailable path: " + utf(p));
#endif
}
inline void parents(path p) {
    for (; !p.empty() && p != p.root_path(); p = p.parent_path())
        if (fs::exists(p))
            fileOK(p);
}
inline void put(const path &p, const string &text) {
    auto tmp = p.parent_path() / (".save-" + token());
    std::ofstream f(tmp, std::ios::binary);
    f.write(text.data(), text.size());
    f.close();
    ensure(bool(f), "Cannot save " + utf(p));
#ifdef _WIN32
    if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(tmp);
        throw std::runtime_error("Cannot replace " + utf(p));
    }
#else
    fs::rename(tmp, p);
#endif
}
struct Lock {
#ifdef _WIN32
    HANDLE h;
    explicit Lock(const path &p) {
        h = CreateFileW(p.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                        FILE_ATTRIBUTE_NORMAL, nullptr);
        ensure(h != INVALID_HANDLE_VALUE,
               "Project is locked or read-only. Close other Studio sessions.");
    }
    ~Lock() { CloseHandle(h); }
#else
    int fd;
    explicit Lock(const path &p) {
        fd = ::open(p.c_str(), O_CREAT | O_RDWR | O_NOFOLLOW, 0600);
        if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) {
            if (fd >= 0)
                close(fd);
            throw std::runtime_error("Project locked");
        }
    }
    ~Lock() { close(fd); }
#endif
    Lock(const Lock &) = delete;
};
inline string sha(const path &p) {
    fileOK(p);
    std::ifstream in(p, std::ios::binary);
    ensure(bool(in), "Cannot hash " + utf(p));
    unsigned char block[32768], sum[32] = {};
#ifdef _WIN32
    struct Handles {
        BCRYPT_ALG_HANDLE alg = nullptr;
        BCRYPT_HASH_HANDLE ctx = nullptr;
        ~Handles() {
            if (ctx)
                BCryptDestroyHash(ctx);
            if (alg)
                BCryptCloseAlgorithmProvider(alg, 0);
        }
    } h;
    ensure(BCryptOpenAlgorithmProvider(&h.alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 &&
               BCryptCreateHash(h.alg, &h.ctx, nullptr, 0, nullptr, 0, 0) >= 0,
           "SHA-256 unavailable");
#else
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> h(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    ensure(h && EVP_DigestInit_ex(h.get(), EVP_sha256(), nullptr) == 1, "SHA-256 unavailable");
#endif
    while (in) {
        in.read((char *)block, sizeof(block));
        auto n = in.gcount();
        if (!n)
            break;
#ifdef _WIN32
        ensure(BCryptHashData(h.ctx, block, ULONG(n), 0) >= 0, "SHA-256 update failed");
#else
        ensure(EVP_DigestUpdate(h.get(), block, n) == 1, "SHA-256 update failed");
#endif
    }
    ensure(in.eof() && !in.bad(), "Incomplete file " + utf(p));
#ifdef _WIN32
    ensure(BCryptFinishHash(h.ctx, sum, 32, 0) >= 0, "SHA-256 failed");
#else
    ensure(EVP_DigestFinal_ex(h.get(), sum, nullptr) == 1, "SHA-256 failed");
#endif
    std::ostringstream out;
    for (auto b : sum)
        out << std::hex << std::setw(2) << std::setfill('0') << int(b);
    return out.str();
}
// No command shell. All output is written outside the repository under inspection.
inline string gitAt(const path &cwd, vector<string> args) {
    auto log = fs::temp_directory_path() / ("daedalus-" + token() + ".log");
    struct Cleanup {
        path p;
        ~Cleanup() {
            std::error_code ec;
            fs::remove(p, ec);
        }
    } clean{log};
    args.insert(args.begin(), {"git", "--no-optional-locks", "-c", "core.fsmonitor=false", "-c",
                               "core.hooksPath=NUL", "-c", "gc.auto=0", "-c", "maintenance.auto=false"});
    int status = 1;
#ifdef _WIN32
    std::wstring cmd;
    for (auto &arg : args) {
        ensure(arg.find('"') == string::npos, "Invalid Git argument");
        cmd += L"\"" + from(arg).wstring() + L"\" ";
    }
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE out = CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
    ensure(out != INVALID_HANDLE_VALUE, "Cannot create Git log");
    HANDLE in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING,
                            0, nullptr);
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = si.hStdOutput = out;
    si.hStdInput = in;
    PROCESS_INFORMATION pi{};
    wchar_t exe[32768];
    DWORD len = SearchPathW(nullptr, L"git.exe", nullptr, 32768, exe, nullptr);
    bool ok = len && len < 32768 &&
              CreateProcessW(exe, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                             cwd.c_str(), &si, &pi);
    CloseHandle(out);
    CloseHandle(in);
    ensure(ok, "Cannot run Git for Windows");
    if (WaitForSingleObject(pi.hProcess, 180000) != WAIT_OBJECT_0) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 3000);
    }
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    status = int(code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
#else
    vector<char *> av;
    for (auto &s : args)
        av.push_back(s.data());
    av.push_back(nullptr);
    int pid = fork();
    ensure(pid >= 0, "Cannot start Git");
    if (!pid) {
        int fd = open(log.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if (fd < 0 || chdir(cwd.c_str()))
            _exit(125);
        dup2(fd, 1);
        dup2(fd, 2);
        close(fd);
        execvp("git", av.data());
        _exit(127);
    }
    int result = 0;
    ensure(waitpid(pid, &result, 0) == pid, "Git process lost");
    if (WIFEXITED(result))
        status = WEXITSTATUS(result);
#endif
    auto text = mission::trim(get(log));
    ensure(!status, "Git verification failed. " + text.substr(0, 420));
    return text;
}
inline bool safe(const string &s) {
    if (s.empty() || s.size() > 16000 || s.find_first_of("\\:\r\n\t\"<>|*?") != string::npos ||
        s.find('\0') != string::npos)
        return false;
    auto p = from(s);
    if (!p.is_relative() || p.has_root_path() || utf(p) != s)
        return false;
    for (auto &a : p) {
        auto v = mission::lower(utf(a));
        if (v.empty() || v.back() == '.' || v.back() == ' ')
            return false;
        auto b = v.substr(0, v.find('.'));
        if (b == "con" || b == "prn" || b == "nul" || b == "aux" ||
            ((b.starts_with("com") || b.starts_with("lpt")) && b.size() == 4 &&
             isdigit((unsigned char)b[3])))
            return false;
    }
    return true;
}
inline bool within(path p, path base) {
    auto a = mission::lower(utf(fs::weakly_canonical(p))),
         b = mission::lower(utf(fs::weakly_canonical(base)));
    return a == b || a.starts_with(b + "/");
}
struct Entry {
    string digest;
    u64 bytes = 0;
    bool operator==(const Entry &) const = default;
};
using Files = std::map<string, Entry>;
inline Files scan(const path &src, bool hash = true) {
    parents(src);
    ensure(fs::is_directory(src), "Missing source directory");
    Files result;
    std::set<string> seen;
    for (const auto &f : fs::recursive_directory_iterator(src)) {
        auto p = f.path();
        fileOK(p);
        auto name = utf(p.lexically_relative(src));
        ensure(safe(name) && seen.insert(mission::lower(name)).second,
               "Unsafe or ambiguous file name: " + name);
        if (name.starts_with("source/.git/") && name.ends_with(".lock"))
            throw std::runtime_error("Git is busy. Close other tools first.");
        if (f.is_directory())
            result[name] = {"-", 0};
        else
            result[name] = {hash ? sha(p) : "?", f.file_size()};
    }
    return result;
}
inline u64 sizeOf(const Files &f) {
    u64 sum = 0;
    for (auto &[name, e] : f)
        sum += e.bytes;
    return sum;
}
inline string base(const path &d) {
    auto s = get(d / "accepted");
    ensure(mission::hash(s),
           "No valid accepted revision. Keep the original. A passing build cannot replace acceptance.");
    return s;
}
inline void validateDecision(const path &d, const string &rev) {
    auto ms = d / "missions";
    if (!fs::is_directory(ms))
        return;
    bool found = false;
    for (auto &item : fs::directory_iterator(ms)) {
        if (!item.is_directory() || !fs::exists(item.path() / "state"))
            continue;
        auto s = mission::State::decode(get(item.path() / "state"));
        if (s.step == mission::Step::accepted && !s.demo && s.tip == rev)
            found = true;
    }
    ensure(found || optional(d / "initial") == rev, "Accepted SHA conflicts with mission history.");
}
inline void verifyRuns(const path &d) {
    auto dir = d / "runs";
    if (!fs::exists(dir))
        return;
    for (auto &e : fs::directory_iterator(dir)) {
        auto p = e.path();
        if (!fs::exists(p / "run.json"))
            continue;
        auto m = get(p / "run.json");
        ensure(m.find("\"run\":\"" + utf(p.filename()) + "\"") != string::npos, "Evidence ID mismatch.");
        for (auto file :
             {"candidate.exe", "fixture.exe", "route.txt", "before/results.tsv", "before/events.csv",
              "before/gate.bmp", "after/results.tsv", "after/events.csv", "after/gate.bmp"}) {
            ensure(m.find("\"" + string(file) + "\":\"" + sha(p / file) + "\"") != string::npos,
                   "Evidence damaged: " + utf(p.filename()) + "/" + file);
        }
    }
}
inline void validateGit(const path &d, bool convert) {
    auto repo = d / "source", db = repo / ".git", work = db / "worktrees";
    ensure(fs::is_directory(db) && !fs::exists(db / "objects/info/alternates") &&
               !fs::exists(db / "commondir") && !fs::exists(db / "modules") &&
               !fs::exists(db / "shallow"),
           "Requires a complete standalone DAEDALUS repository.");
    auto config = mission::lower(get(db / "config"));
    ensure(!fs::exists(db / "config.worktree") && !fs::exists(db / "objects/info/http-alternates"),
           "Unsupported external Git configuration.");
    for (auto s : {"[include", "worktree =", "worktree=", "partialclone", "promisor = true",
                   "objectformat = sha256"})
        ensure(config.find(s) == string::npos, "Unsupported external Git configuration.");
    vector<path> tasks;
    if (fs::is_directory(work))
        for (auto &item : fs::directory_iterator(work)) {
            auto w = item.path();
            auto key = utf(w.filename());
            ensure(item.is_directory() && safe(key) && mission::trim(get(w / "commondir")) == "../..",
                   "Unsupported worktree layout.");
            auto task = d / "tasks" / w.filename();
            ensure(fs::is_regular_file(task / ".git"), "Missing task for Git worktree " + key);
            auto link = mission::trim(get(task / ".git")), back = mission::trim(get(w / "gitdir"));
            std::replace(link.begin(), link.end(), '\\', '/');
            std::replace(back.begin(), back.end(), '\\', '/');
            ensure(link.starts_with("gitdir: ") && link.ends_with("/source/.git/worktrees/" + key) &&
                       back.ends_with("/tasks/" + key + "/.git"),
                   "Unpaired worktree " + key);
            if (!convert) {
                ensure(link == "gitdir: ../../source/.git/worktrees/" + key &&
                           back == "../../../../tasks/" + key + "/.git",
                       "External worktree link. Restore from a verified snapshot.");
            }
            if (convert) {
                put(task / ".git", "gitdir: ../../source/.git/worktrees/" + key + "\n");
                put(w / "gitdir", "../../../../tasks/" + key + "/.git\n");
            }
            tasks.push_back(task);
        }
    if (fs::exists(d / "tasks"))
        for (auto &entry : fs::directory_iterator(d / "tasks")) {
            if (entry.is_directory() && fs::exists(entry.path() / ".git"))
                ensure(fs::is_directory(work / entry.path().filename()), "Unregistered Git task.");
        }
    if (convert) {
        gitAt(repo, {"config", "--local", "core.repositoryformatversion", "1"});
        gitAt(repo, {"config", "--local", "extensions.relativeWorktrees", "true"});
        if (config.find("[remote \"origin\"]") != string::npos)
            gitAt(repo, {"config", "--local", "remote.origin.url", "."});
    }
    auto rev = base(d);
    gitAt(repo, {"cat-file", "-e", rev + "^{commit}"});
    gitAt(repo, {"fsck", "--full", "--no-dangling"});
    for (auto &t : tasks) {
        ensure(fs::equivalent(from(gitAt(t, {"rev-parse", "--show-toplevel"})), t),
               "Task points outside project.");
        ensure(fs::equivalent(from(gitAt(t, {"rev-parse", "--absolute-git-dir"})), work / t.filename()),
               "Wrong worktree metadata.");
        gitAt(t, {"rev-parse", "--verify", "HEAD"});
    }
    validateDecision(d, rev);
}

struct Snapshot {
    string rev, kind;
    long long date = 0;
    Files files;
    string encode() const {
        std::ostringstream os;
        os << "DLS1 " << rev << " " << kind << " " << date << "\n";
        for (auto &[name, e] : files)
            os << e.digest << " " << e.bytes << " " << name << "\n";
        return os.str();
    }
    static Snapshot load(const path &dir, bool deep = true) {
        parents(dir);
        fileOK(dir / "manifest");
        fileOK(dir / "seal");
        fileOK(dir / "files");
        ensure(sha(dir / "manifest") == get(dir / "seal"), "Damaged snapshot manifest.");
        Snapshot s;
        string head, line;
        std::istringstream in(get(dir / "manifest"));
        ensure(bool(in >> head >> s.rev >> s.kind >> s.date) && head == "DLS1" && mission::hash(s.rev) &&
                   safe(s.kind),
               "Incompatible snapshot.");
        std::getline(in, line);
        std::set<string> seen;
        while (std::getline(in, line)) {
            std::istringstream row(line);
            Entry e;
            string name;
            ensure(bool(row >> e.digest >> e.bytes) && row.get() == ' ' &&
                       bool(std::getline(row, name)) && safe(name) &&
                       seen.insert(mission::lower(name)).second,
                   "Unsafe snapshot path.");
            ensure(e.digest == "-" || hex(e.digest, 64), "Malformed snapshot object.");
            if (deep && e.digest != "-") {
                auto blob = dir / "files" / e.digest;
                fileOK(blob);
                ensure(fs::file_size(blob) == e.bytes && sha(blob) == e.digest,
                       "Backup damaged at " + name);
            }
            s.files.emplace(name, e);
        }
        ensure(s.files.contains("accepted") && s.files.contains("source/.git/HEAD"),
               "Snapshot missing required data.");
        return s;
    }
};
inline void room(const path &p, u64 bytes) {
    auto info = fs::space(p);
    ensure(bytes <= info.available && info.available - bytes > 8 * 1024 * 1024,
           "Insufficient free space. Choose a larger drive.");
}
inline vector<path> list(const path &project) {
    vector<path> v;
    auto dir = project / "history";
    parents(dir);
    if (fs::exists(dir))
        for (auto &e : fs::directory_iterator(dir)) {
            if (e.is_directory() && utf(e.path().filename()).starts_with("save-")) {
                fileOK(e.path());
                v.push_back(e.path());
            }
        }
    std::sort(v.rbegin(), v.rend());
    return v;
}
inline path capture(const path &data, const path &project, string reason, bool pin = false,
                    Progress report = {}) {
    ensure(!within(project / "history", data), "Backups must be outside the data folder.");
    if (report)
        report("Indexing project files");
    auto rev = base(data);
    auto history = project / "history";
    parents(history);
    fs::create_directories(history);
    Snapshot s{rev, reason, now(), scan(data)};
    validateDecision(data, rev);
    verifyRuns(data);
    room(history, sizeOf(s.files));
    auto tmp = history / ("building-" + token()), dest = history / ("save-" + stamp());
    ensure(fs::create_directory(tmp), "Cannot stage snapshot");
    try {
        fs::create_directory(tmp / "files");
        if (report)
            report("Saving source, branches, tasks and evidence");
        for (auto &[file, e] : s.files) {
            if (e.digest == "-")
                continue;
            auto out = tmp / "files" / e.digest;
            if (!fs::exists(out)) {
                fs::copy_file(data / from(file), out);
#ifdef _WIN32
                ensure(SetFileAttributesW(out.c_str(), FILE_ATTRIBUTE_NORMAL) != 0,
                       "Cannot store a backup object.");
#endif
            }
        }
        put(tmp / "manifest", s.encode());
        put(tmp / "seal", sha(tmp / "manifest"));
        if (pin)
            put(tmp / "protected", "milestone");
        if (report)
            report("Verifying SHA-256 checksums");
        Snapshot::load(tmp);
        ensure(scan(data) == s.files, "Source changed during backup. Stop active tasks and retry.");
        fs::rename(tmp, dest);
    } catch (...) {
        std::error_code ec;
        fs::remove_all(tmp, ec);
        throw;
    }
    return dest;
}
inline void restoreFiles(const path &snap, const path &out, Progress report = {}) {
    if (report)
        report("Checking all snapshot files");
    auto s = Snapshot::load(snap);
    ensure(!fs::exists(out), "Restore destination exists");
    room(out.parent_path(), sizeOf(s.files));
    ensure(fs::create_directory(out), "Cannot stage recovery.");
    for (auto &[file, e] : s.files) {
        auto target = out / from(file);
        if (e.digest == "-")
            fs::create_directories(target);
        else {
            fs::create_directories(target.parent_path());
            fs::copy_file(snap / "files" / e.digest, target);
        }
    }
    ensure(scan(out) == s.files && base(out) == s.rev, "Restore verification failed");
    if (report)
        report("Reconnecting Git tasks inside the copy");
    validateGit(out, true);
    verifyRuns(out);
}
struct Settings {
    string uuid, engine, github = "-";
    int hours = 24, keep = 12, gb = 10, policy = 1;
    string encode() const {
        std::ostringstream out;
        out << "PROJECT1 " << uuid << " " << engine << " " << hours << " " << keep << " " << gb << " "
            << policy << " " << github;
        return out.str();
    }
    static Settings load(const path &p) {
        parents(p);
        fileOK(p / "project.dls");
        std::istringstream in(get(p / "project.dls"));
        Settings s;
        string tag, extra;
        ensure(
            bool(in >> tag >> s.uuid >> s.engine >> s.hours >> s.keep >> s.gb >> s.policy >> s.github) &&
                !(in >> extra) && tag == "PROJECT1" && hex(s.uuid, 32) && mission::hash(s.engine) &&
                s.hours >= 0 && s.hours <= 8760 && s.keep >= 1 && s.keep <= 500 && s.gb >= 1 &&
                s.gb <= 10000 && s.policy >= 0 && s.policy <= 2,
            "Unsupported or damaged project metadata");
        return s;
    }
    void save(const path &p) const { put(p / "project.dls", encode()); }
};
inline void fresh(const path &dest) {
    ensure(!dest.filename().empty() && safe(utf(dest.filename())) && dest.is_absolute(),
           "Select an absolute destination with a new folder name.");
    parents(dest.parent_path());
    ensure(!fs::exists(dest), "That folder exists. Open it or choose another name.");
    for (auto p = dest.parent_path(); p != p.root_path() && !p.empty(); p = p.parent_path())
        ensure(!fs::exists(p / "project.dls") && !fs::exists(p / "DAEDALUS.exe") &&
                   !fs::exists(p / ".git"),
               "Choose a folder outside projects, Git and Studio.");
}
struct Stage {
    path dest, tmp;
    explicit Stage(path target) : dest(target) {
        fresh(target);
        fs::create_directories(target.parent_path());
        tmp = target.parent_path() / (".import-" + token());
        ensure(fs::create_directory(tmp), "Cannot create staging area.");
    }
    Stage(const Stage &) = delete;
    ~Stage() {
        if (!tmp.empty()) {
            std::error_code ec;
            fs::remove_all(tmp, ec);
        }
    }
    void finish(string engine, string source) {
        Settings s{token(), engine};
        if (fs::exists(tmp / "local" / "backup-settings")) {
            std::istringstream settings(get(tmp / "local" / "backup-settings"));
            ensure(bool(settings >> s.hours >> s.keep >> s.gb), "Invalid backup settings.");
        }
        s.save(tmp);
        Settings::load(tmp);
        put(tmp / "provenance", source);
        put(tmp / "backup-time", std::to_string(now()));
        put(tmp / "verify-on-open", base(tmp / "local"));
        ensure(!fs::exists(dest), "Project already exists.");
        fs::rename(tmp, dest);
        tmp.clear();
    }
};
inline void migrate(const path &data, const path &dest, string engine, Progress report = {}) {
    ensure(!within(dest, data), "Do not import into the original project.");
    Stage stage(dest);
    auto saved = capture(data, stage.tmp, "import", true, report);
    restoreFiles(saved, stage.tmp / "local", report);
    ensure(scan(data) == Snapshot::load(saved, false).files, "The original changed during import.");
    stage.finish(engine, "Imported 0.3 / " + base(data));
}
inline void recover(const path &snap, const path &dest, string engine, Progress report = {}) {
    ensure(!within(dest, snap), "Select a destination outside the backup.");
    Stage stage(dest);
    restoreFiles(snap, stage.tmp / "local", report);
    capture(stage.tmp / "local", stage.tmp, "recovered", true, report);
    stage.finish(engine, "Restored / " + utf(snap.filename()));
}
inline void create(const path &bundle, const path &dest, string engine, Progress report = {}) {
    Stage stage(dest);
    auto d = stage.tmp / "local";
    fs::create_directory(d);
    if (report)
        report("Creating a private local project");
    gitAt(d, {"clone", "--quiet", utf(bundle), "source"});
    put(d / "accepted", engine);
    put(d / "initial", engine);
    validateGit(d, true);
    capture(d, stage.tmp, "initial", true, report);
    stage.finish(engine, "Switchyard template");
    fs::remove(dest / "verify-on-open");
}
// Retire only complete, known, unprotected backups after a new verified snapshot exists.
inline bool retain(const path &p, const path &latest, int count, u64 maxBytes) {
    auto all = list(p);
    ensure(!all.empty() && std::find(all.begin(), all.end(), latest) != all.end(), "Missing new backup");
    Snapshot::load(latest);
    u64 bytes = 0;
    vector<std::pair<path, u64>> eligible;
    for (auto &dir : all) {
        auto size = sizeOf(scan(dir, false));
        bytes += size;
        if (dir == latest || fs::exists(dir / "protected"))
            continue;
        eligible.emplace_back(dir, size);
    }
    int total = int(all.size());
    while (!eligible.empty() && (total > count || bytes > maxBytes)) {
        auto [dir, n] = eligible.back();
        eligible.pop_back();
        auto s = Snapshot::load(dir);
        std::set<string> known = {"manifest", "seal", "files"};
        for (auto &[file, e] : s.files)
            if (e.digest != "-")
                known.insert("files/" + e.digest);
        auto inventory = scan(dir, false);
        ensure(known.size() == inventory.size() &&
                   std::all_of(inventory.begin(), inventory.end(),
                               [&](auto &it) { return known.contains(it.first); }),
               "Unrecognized backup files. Retention stopped.");
        if (fs::exists(dir / "protected"))
            continue;
        auto old = dir.parent_path() / ("retiring-" + token());
        fs::rename(dir, old);
        fs::remove_all(old);
        bytes -= n;
        --total;
    }
    return total <= count && bytes <= maxBytes;
}
inline bool due(const path &p, int hours) {
    if (!hours)
        return false;
    auto last = optional(p / "backup-time");
    return last.empty() || now() - std::stoll(last) >= hours * 3600LL;
}
inline bool backup(const path &p, string kind, bool pin = false, Progress progress = {}) {
    auto policy = Settings::load(p);
    put(p / "local" / "backup-settings", std::to_string(policy.hours) + " " +
                                             std::to_string(policy.keep) + " " +
                                             std::to_string(policy.gb));
    auto latest = capture(p / "local", p, kind, pin, progress);
    put(p / "backup-time", std::to_string(now()));
    auto fits = retain(p, latest, policy.keep, u64(policy.gb) * 1024 * 1024 * 1024);
    if (!fits)
        put(p / "retention-warning", "Protected snapshots exceed limits");
    else
        fs::remove(p / "retention-warning");
    return fits;
}
inline void checkProject(const path &p) {
    Settings::load(p);
    auto d = p / "local";
    scan(d, false);
    validateGit(d, false);
    auto check = optional(p / "verify-on-open");
    ensure(check.empty() || check == base(d), "Accepted revision changed during recovery.");
}
inline bool idOK(const string &key) {
    return key.size() == 19 && key.find_first_not_of("0123456789-") == string::npos;
}
// Hash the exact report, observations and captures in stable filename order.
inline string evidenceSeal(const path &dir) {
    string list;
    for (auto &[name, e] : scan(dir))
        list += e.digest + " " + name + "\n";
    return list;
}
inline string qualityProof(const path &d, const path &m, const string &rev) {
    std::istringstream proof(get(m / "verified.txt"));
    string value, tag, id, seal, rules, extra;
    for (int i = 0; i < 7; i++)
        ensure(bool(proof >> value), "Missing verification record.");
    if (!(proof >> tag)) {
        ensure(!fs::exists(m / "qa-v1") && !fs::exists(m / "qa-run"),
               "Missing QA receipt. Rebuild before accepting.");
        return {};
    }
    ensure(tag == "QA1" && bool(proof >> id >> seal >> rules) && !(proof >> extra) && idOK(id) &&
               get(m / "qa-run") == id && sha(m / "qa-checks") == rules,
           "Test plan changed since review.");
    auto q = d / "quality" / id;
    ensure(get(q / "revision") == rev && get(q / "verdict") == "PASS" && sha(m / "qa-files") == seal &&
               evidenceSeal(q) == get(m / "qa-files"),
           "Report or screenshots changed. Rebuild before accepting.");
    return "QA1 " + rules + " " + sha(m / "verified.txt");
}
inline void reviewProof(const path &m, const string &rev) {
    ensure(get(m / "qa-review") == rev + " " + sha(m / "verified.txt") + " " + sha(m / "feedback.txt") &&
               mission::verdict(get(m / "feedback.txt")) != "REQUEST CHANGES",
           "Review or evidence changed after sign-off.");
}
inline string inherited(const path &d) {
    std::set<string> seen;
    string rules;
    auto receipts = d / "decisions";
    if (fs::is_directory(d / "missions"))
        for (auto &entry : fs::directory_iterator(d / "missions")) {
            auto m = entry.path();
            if (fs::exists(m / "qa-v1") && fs::exists(m / "state") &&
                mission::State::decode(get(m / "state")).step == mission::Step::accepted)
                ensure(fs::exists(receipts / (utf(m.filename()) + ".txt")),
                       "Missing protected approval. Restore a verified copy.");
        }
    if (!fs::exists(receipts))
        return {};
    for (auto &e : fs::directory_iterator(receipts)) {
        auto k = utf(e.path().stem());
        if (!idOK(k) || e.path().extension() != ".txt")
            continue;
        auto m = d / "missions" / k;
        std::istringstream lines(get(e.path()));
        string line, hash, proof, tag;
        std::getline(lines, line);
        std::getline(lines, line);
        if (!(lines >> tag)) {
            ensure(!fs::exists(m / "qa-v1"), "Missing protected assertion record.");
            continue;
        }
        ensure(tag == "QA1" && bool(lines >> hash >> proof) && sha(m / "qa-checks") == hash &&
                   sha(m / "verified.txt") == proof,
               "Accepted tests changed. Restore a verified copy.");
        for (auto &r : quality::parse(get(m / "qa-checks")))
            if (seen.insert(r.line()).second)
                rules += r.line() + "\n";
    }
    return rules;
}
inline void beginDecision(const path &d, string key, string build, string run, const mission::State &s) {
    ensure(s.step == mission::Step::accepted && !s.demo && idOK(key) && idOK(build) && idOK(run) &&
               base(d) == s.base,
           "Invalid decision");
    ensure(!fs::exists(d / "accepting"), "Recover the interrupted decision first.");
    auto proof = qualityProof(d, d / "missions" / key, s.tip);
    if (!proof.empty())
        reviewProof(d / "missions" / key, s.tip);
    put(d / "accepting",
        key + " " + build + " " + run + "\n" + s.encode() + (proof.empty() ? "" : "\n" + proof));
}
inline void finishDecision(const path &d) {
    if (!fs::exists(d / "accepting"))
        return;
    auto record = get(d / "accepting");
    std::istringstream in(record);
    string key, b, r, encoded;
    ensure(bool(in >> key >> b >> r) && idOK(key) && idOK(b) && idOK(r), "Invalid pending acceptance.");
    std::getline(in, encoded);
    std::getline(in, encoded);
    auto s = mission::State::decode(encoded);
    auto m = d / "missions" / key;
    ensure(s.step == mission::Step::accepted && !s.demo && (base(d) == s.base || base(d) == s.tip),
           "Conflicting recovery state.");
    auto prior = mission::State::decode(get(m / "state"));
    ensure((prior.step == mission::Step::ready || prior.step == mission::Step::accepted) &&
               prior.tip == s.tip && prior.base == s.base && !prior.demo,
           "Review state changed.");
    std::istringstream proof(get(m / "verified.txt"));
    string rev, build, run, binHash, runHash, patchHash, evidenceHash;
    proof >> rev >> build >> run >> binHash >> runHash >> patchHash >> evidenceHash;
    ensure(binHash == sha(d / "builds" / b / "Switchyard.exe") &&
               runHash == sha(d / "runs" / r / "run.json") && patchHash == sha(m / "changes.diff") &&
               evidenceHash == sha(m / "evidence.txt"),
           "Acceptance hashes changed.");
    ensure(get(d / "builds" / b / "commit") == s.tip &&
               get(m / "verified.txt").starts_with(s.tip + "\n" + b + "\n" + r + "\n"),
           "Missing acceptance evidence.");
    string sealed;
    std::getline(in, sealed);
    if (!sealed.empty())
        reviewProof(m, s.tip);
    ensure(qualityProof(d, m, s.tip) == sealed, "QA evidence changed during acceptance.");
    auto receipt = d / "decisions";
    fs::create_directories(receipt);
    put(receipt / (key + ".txt"), record);
    put(d / "task", key);
    put(d / "accepted-build", b);
    put(d / "active", b);
    put(d / "last", r);
    put(d / "good", s.tip);
    put(m / "state", s.encode());
    put(d / "accepted", s.tip);
    put(d.parent_path() / "backup-required", s.tip);
    fs::remove(d / "accepting");
}
inline void settleBackup(const path &p) {
    if (!fs::exists(p / "backup-required"))
        return;
    auto ok = backup(p, "accepted");
    fs::remove(p / "backup-required");
    if (Settings::load(p).policy == 2)
        put(p / "offer-publish", base(p / "local"));
    if (!ok)
        put(p / "retention-warning", "Protected snapshots exceed limits");
}
} // namespace vault
