#pragma once
#include "windows.hpp"
#include "vault.hpp"
#include "report.hpp"
#include <bcrypt.h>
#include <iomanip>
#include <atomic>
#include <thread>
#include <chrono>
#ifndef DAEDALUS_REV
#define DAEDALUS_REV "unversioned"
#endif
namespace desk {
using namespace ui;
using std::string;
inline std::atomic<bool> cancel{false};
struct Stop {
    wstring why;
};
inline wstring wide(string s) {
    return wstring(s.begin(), s.end());
}
inline string read(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
inline void plain(fs::path path);
inline void write(const fs::path &file, const string &data) {
    auto tmp = file;
    tmp += ".partial";
    plain(file);
    plain(tmp);
    {
        std::ofstream o(tmp, std::ios::binary);
        o.exceptions(std::ios::badbit | std::ios::failbit);
        o << data;
        o.close();
    }
    if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        throw Stop{L"Cannot save file. Extract to a writable directory."};
}
inline string id() {
    SYSTEMTIME t;
    GetSystemTime(&t);
    char b[40];
    snprintf(b, sizeof b, "%04d%02d%02d-%02d%02d%02d-%03d", t.wYear, t.wMonth, t.wDay, t.wHour,
             t.wMinute, t.wSecond, t.wMilliseconds);
    return b;
}
inline bool valid(const string &name) {
    return name.size() == 19 && name[8] == '-' && name[15] == '-' &&
           name.find_first_not_of("0123456789-") == string::npos;
}
inline bool revision(const string &sha) {
    return sha.size() == 40 && sha.find_first_not_of("0123456789abcdef") == string::npos;
}
inline fs::path project;
inline std::unique_ptr<vault::Lock> projectLock;
inline fs::path local() {
    if (project.empty())
        throw Stop{L"Select a project in the library."};
    return project / "local";
}
inline fs::path repo() {
    return local() / "source";
}
inline fs::path task() {
    auto name = read(local() / "task");
    return valid(name) ? local() / "tasks" / name : fs::path{};
}
inline fs::path game() {
    auto name = read(local() / "active");
    return valid(name) ? local() / "builds" / name / "Switchyard.exe" : root() / "Switchyard.exe";
}
inline void plain(fs::path path) {
    auto base = vault::within(path, local()) ? local().lexically_normal() : root().lexically_normal();
    auto rel = path.lexically_normal().lexically_relative(base);
    if (rel.empty() || *rel.begin() == L"..")
        throw Stop{L"Path outside the extracted project."};
    for (auto &part : rel) {
        base /= part;
        DWORD attr = GetFileAttributesW(base.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            throw Stop{L"Linked paths cannot be used for task storage."};
    }
}
struct Handle {
    HANDLE h;
    Handle(HANDLE v) : h(v) {}
    ~Handle() {
        if (h && h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    operator HANDLE() const { return h; }
    Handle(const Handle &) = delete;
};
inline wstring quote(const fs::path &p) {
    return L"\"" + p.wstring() + L"\"";
}
inline fs::path tool(const wchar_t *exe) {
    wchar_t buf[32768];
    auto count = SearchPathW(nullptr, exe, nullptr, 32768, buf, nullptr);
    if (!count || count >= 32768)
        throw Stop{wstring(exe) + L" missing. See START HERE for developer prerequisites."};
    return buf;
}
inline void exec(const fs::path &exe, wstring args, const fs::path &cwd, int timeout,
                 const fs::path &log, const fs::path &input = {}, const fs::path &diagnostics = {}) {
    if (!input.empty())
        plain(input);
    if (!diagnostics.empty())
        plain(diagnostics);
    if (cancel)
        throw Stop{L"Cancelled. Existing results preserved."};
    plain(log);
    plain(cwd);
    SECURITY_ATTRIBUTES sa{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    Handle out(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &sa, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr));
    Handle err(diagnostics.empty() ? nullptr
                                   : CreateFileW(diagnostics.c_str(), GENERIC_WRITE, FILE_SHARE_READ,
                                                 &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    Handle nul(CreateFileW(input.empty() ? L"NUL" : input.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
    Handle job(CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info = {};
    info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (out == INVALID_HANDLE_VALUE || nul == INVALID_HANDLE_VALUE || err == INVALID_HANDLE_VALUE ||
        !job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &info, sizeof(info)))
        throw Stop{L"Cannot create job or log."};
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = out;
    si.hStdError = diagnostics.empty() ? out.h : err.h;
    si.hStdInput = nul;
    PROCESS_INFORMATION pi = {};
    wstring cmd = quote(exe) + L" " + args;
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                        CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, cwd.c_str(), &si, &pi))
        throw Stop{L"Launch failed for " + exe.filename().wstring() + L" (code " +
                   std::to_wstring(GetLastError()) + L")"};
    Handle proc(pi.hProcess), thread(pi.hThread);
    if (!AssignProcessToJobObject(job, proc) || ResumeThread(thread) == DWORD(-1)) {
        TerminateProcess(proc, 1);
        throw Stop{L"Cannot supervise the child process."};
    }
    auto start = GetTickCount64();
    while (WaitForSingleObject(proc, 80) == WAIT_TIMEOUT) {
        if (cancel || GetTickCount64() - start > DWORD(timeout) * 1000) {
            TerminateJobObject(job, 1);
            WaitForSingleObject(proc, 2000);
            throw Stop{cancel ? L"Cancelled. The previous build is safe."
                              : L"Time limit exceeded. Process stopped."};
        }
    }
    DWORD code = 1;
    GetExitCodeProcess(proc, &code);
    if (code) {
        auto text = read(diagnostics.empty() ? log : diagnostics);
        auto pos = text.find("error");
        if (pos == string::npos)
            pos = 0;
        auto line = text.substr(pos, 110);
        std::replace_if(line.begin(), line.end(), [](char c) { return c == '\n' || c == '\r'; }, ' ');
        throw Stop{exe.filename().wstring() + L" failed (" + std::to_wstring(code) + L"). " +
                   wide(line)};
    }
}
inline string digest(const fs::path &file) {
    std::ifstream in(file, std::ios::binary);
    if (!in)
        throw Stop{L"Missing artifact."};
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0)
        throw Stop{L"SHA-256 unavailable."};
    bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) >= 0;
    unsigned char block[16384], sum[32] = {};
    while (ok && in) {
        in.read((char *)block, sizeof block);
        auto n = in.gcount();
        if (n)
            ok = BCryptHashData(hash, block, ULONG(n), 0) >= 0;
    }
    ok = ok && in.eof() && BCryptFinishHash(hash, sum, sizeof sum, 0) >= 0;
    if (hash)
        BCryptDestroyHash(hash);
    BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok)
        throw Stop{L"Cannot hash the evidence."};
    std::ostringstream hex;
    for (auto b : sum)
        hex << std::hex << std::setfill('0') << std::setw(2) << int(b);
    return hex.str();
}
inline string git(const fs::path &cwd, wstring args) {
    auto log = local() / "git.log";
    exec(tool(L"git.exe"), args, cwd, 90, log, {}, local() / "git-error.log");
    auto data = read(log);
    while (!data.empty() && (data.back() == '\r' || data.back() == '\n'))
        data.pop_back();
    return data;
}
inline string baseline() {
    auto sha = read(local() / "accepted");
    if (!revision(sha))
        throw Stop{L"Invalid accepted revision"};
    return sha;
}
inline string newTask(bool restore, bool select = true) {
    string sha = restore ? read(local() / "good") : baseline();
    if (!revision(sha))
        throw Stop{L"Run the checks on a committed build before restoring."};
    plain(repo());
    if (!fs::exists(repo() / ".git"))
        throw Stop{L"Missing repository. Use Restore copy in Project library."};
    auto name = id();
    auto path = local() / "tasks" / name;
    plain(path);
    fs::create_directories(path.parent_path());
    git(repo(),
        L"worktree add --relative-paths -b task/" + wide(name) + L" " + quote(path) + L" " + wide(sha));
    if (select)
        write(local() / "task", name);
    return name;
}
inline void build() {
    auto p = task();
    if (p.empty())
        throw Stop{L"Create a task first."};
    plain(p);
    auto sha = git(p, L"rev-parse HEAD");
    if (!revision(sha))
        throw Stop{L"Invalid Git revision."};
    if (!git(p, L"status --porcelain").empty())
        throw Stop{L"Commit the task changes before building so the evidence can identify this exact "
                   L"revision."};
    auto cmake = tool(L"cmake.exe");
    auto name = id();
    auto b = local() / "builds" / name;
    plain(b);
    fs::create_directories(b);
    exec(cmake, L"-S " + quote(p) + L" -B " + quote(b) + L" -DCMAKE_BUILD_TYPE=Release", p, 120,
         local() / "configure.log");
    exec(cmake, L"--build " + quote(b) + L" --config Release --target Switchyard", p, 300,
         local() / "build.log");
    if (!fs::exists(b / "Switchyard.exe") || git(p, L"rev-parse HEAD") != sha ||
        !git(p, L"status --porcelain").empty())
        throw Stop{L"Build missing or source changed. Previous binary kept."};
    write(b / "commit", sha);
    write(local() / "active", name);
}
inline string commit() {
    return game().parent_path() == root() ? DAEDALUS_REV : read(game().parent_path() / "commit");
}
inline string run(fs::path candidate = {}, string revisionOverride = {}) {
    auto name = id();
    auto d = local() / "runs" / name;
    plain(d);
    bool trial = !candidate.empty();
    if (!trial)
        candidate = game();
    plain(candidate);
    fs::create_directories(d);
    auto sha = trial ? revisionOverride : commit();
    if (!revision(sha))
        throw Stop{L"Build requires a recorded Git commit."};
    auto bin = d / "candidate.exe", fixture = d / "fixture.exe";
    fs::copy_file(candidate, bin);
    fs::copy_file(root() / "ClockFixture.exe", fixture);
    fs::copy_file(root() / "route.txt", d / "route.txt");
    for (auto group : {"before", "after"}) {
        auto dest = d / group;
        fs::create_directory(dest);
        exec(group == string("before") ? fixture : bin,
             L"--replay " + quote(d / "route.txt") + L" " + quote(dest), d, 20, dest / "process.log");
    }
    auto before = report::Score::read(d / "before"), after = report::Score::read(d / "after");
    if (before.ticks != std::array<int, 3>{720, 360, 180} || before.end[2] != -1)
        throw Stop{L"Reference fault was not reproduced."};
    std::ostringstream data;
    data << "{\n  \"schema\":1, \"project\":\"switchyard\", \"run\":\"" << name << "\",\n  \"commit\":\""
         << sha << "\", \"referenceSource\":\"" << DAEDALUS_REV
         << "\",\n  \"tool\":\"DAEDALUS 0.5.3\", \"environment\":\"win64\", \"tickHz\":120,\n  "
            "\"verdict\":\""
         << (after.pass() ? "pass" : "fail") << "\",\n  \"sha256\":{\n";
    int i = 0;
    for (string file :
         {"candidate.exe", "fixture.exe", "route.txt", "before/results.tsv", "before/events.csv",
          "before/gate.bmp", "after/results.tsv", "after/events.csv", "after/gate.bmp"}) {
        if (i++)
            data << ",\n";
        data << "    \"" << file << "\":\"" << digest(d / file) << "\"";
    }
    data << "\n  }\n}\n";
    write(d / "run.json", data.str());
    if (trial)
        return name;
    if (after.pass())
        write(local() / "good", sha);
    write(local() / "last", name);
    return name;
}
} // namespace desk
