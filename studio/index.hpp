#pragma once
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace intelligence {
namespace fs = std::filesystem;
using std::string;
using std::vector;

inline string utf8(const fs::path &path) {
    auto v = path.generic_u8string();
    return string(v.begin(), v.end());
}
inline string lower(string v) {
    for (auto &c : v)
        c = char(std::tolower((unsigned char)c));
    return v;
}
inline string sql(const string &s) {
    string r = "'";
    for (char c : s) {
        if (!c)
            throw std::runtime_error("Unexpected NUL");
        r += c;
        if (c == '\'')
            r += c;
    }
    return r + "'";
}
inline string readText(const fs::path &p) {
    std::ifstream in(p, std::ios::binary);
    if (!in || fs::file_size(p) > 1024 * 1024)
        throw std::runtime_error("Missing or oversized source file");
    return {std::istreambuf_iterator<char>(in), {}};
}
inline bool linked(const fs::path &p) {
#ifdef _WIN32
    const auto a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
#else
    return fs::is_symlink(p);
#endif
}
// Load only the small, stable C API used here. No SDK, service or separate DB install on Windows.
struct sqlite3;
class Database {
    using RowFn = int (*)(void *, int, char **, char **);
    using Open = int (*)(const char *, sqlite3 **);
    using Exec = int (*)(sqlite3 *, const char *, RowFn, void *, char **);
    using Close = int (*)(sqlite3 *);
    sqlite3 *db = nullptr;
    Exec execute = nullptr;
    Close close = nullptr;
    template <class T> static T get(const char *name) {
#ifdef _WIN32
        static auto lib = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto proc = lib ? GetProcAddress(lib, name) : nullptr;
#else
        static auto lib = dlopen("libsqlite3.so.0", RTLD_NOW | RTLD_LOCAL);
        auto proc = lib ? dlsym(lib, name) : nullptr;
#endif
        if (!proc)
            throw std::runtime_error("SQLite runtime missing");
        return reinterpret_cast<T>(proc);
    }

  public:
    Database(const Database &) = delete;
    explicit Database(const fs::path &file) {
        if (linked(file))
            throw std::runtime_error("Linked database");
        execute = get<Exec>("sqlite3_exec");
        close = get<Close>("sqlite3_close");
        if (get<Open>("sqlite3_open")(utf8(file).c_str(), &db) != 0) {
            if (db)
                close(db);
            throw std::runtime_error("Cannot open local index");
        }
    }
    ~Database() {
        if (db)
            close(db);
    }
    using Table = vector<vector<string>>;
    Table query(const string &statement) {
        Table rows;
        auto add = [](void *user, int count, char **values, char **) -> int {
            try {
                auto &v = *static_cast<Table *>(user);
                v.emplace_back();
                for (int i = 0; i < count; i++)
                    v.back().push_back(values[i] ? values[i] : "");
                return 0;
            } catch (...) {
                return 1;
            }
        };
        if (execute(db, statement.c_str(), add, &rows, nullptr))
            throw std::runtime_error("Cannot read or update local SQLite database");
        return rows;
    }
};
struct Hit {
    string path, source;
    int line, score;
};
struct Catalog {
    Database db;
    string scope, revision;
    int files = 0, lines = 0;
    Catalog(fs::path location, string project, string rev)
        : db(location), scope(project), revision(rev) {
        db.query("PRAGMA trusted_schema=OFF; CREATE TABLE IF NOT EXISTS source(project TEXT,revision "
                 "TEXT,path TEXT,n INTEGER,body TEXT);"
                 "CREATE INDEX IF NOT EXISTS source_ix ON source(project,revision);"
                 "CREATE TABLE IF NOT EXISTS draft(project TEXT PRIMARY KEY,goal TEXT,notes TEXT,query "
                 "TEXT,role TEXT,version TEXT);");
    }
    string where() const { return " WHERE project=" + sql(scope) + " AND revision=" + sql(revision); }
    void refresh(const fs::path &root, const vector<string> &paths) {
        if (!fs::is_directory(root) || linked(root))
            throw std::runtime_error("Missing or linked project");
        files = lines = 0;
        db.query("BEGIN IMMEDIATE");
        try {
            db.query("DELETE FROM source WHERE project=" + sql(scope));
            for (auto &name : paths) {
                auto rel = fs::path(std::u8string(name.begin(), name.end()));
                if (rel.empty() || rel.has_root_path() || name.find(':') != string::npos ||
                    name.find('\\') != string::npos)
                    throw std::runtime_error("Invalid project path");
                auto p = root;
                bool skip = false;
                for (auto &part : rel) {
                    if (part == ".." || part == ".")
                        throw std::runtime_error("Invalid path traversal");
                    if (part.native().empty() || part.native()[0] == '.') {
                        skip = true;
                        break;
                    }
                    p /= part;
                    if (linked(p))
                        throw std::runtime_error("Linked source is excluded");
                }
                if (skip || !fs::is_regular_file(p))
                    continue;
                auto ext = lower(rel.extension().string());
                static const std::set<string> allow = {".cpp", ".h", ".hpp", ".py", ".rc", ".ico", ".hlsl", ".dview", ".dscene", ".dpatch"};
                if (name == "engine/shaders/shader_pack.hpp")
                    continue;
                if (!allow.count(ext) && name != "CMakeLists.txt" &&
                    name != "samples/switchyard/route.txt" && name != "contracts/run.schema.json" &&
                    name != "contracts/viewport.json" && name != "contracts/scene.json")
                    continue;
                if (++files > 500)
                    throw std::runtime_error("Project exceeds preview limits");
                auto content = ext == ".ico" ? string("[icon asset]") : readText(p);
                std::istringstream in(content);
                string line;
                int n = 0;
                string prefix = "INSERT INTO source VALUES(" + sql(scope) + "," + sql(revision) + "," +
                                sql(name) + ",";
                while (std::getline(in, line)) {
                    ++n;
                    if (line.size() > 2048 || line.find('\0') != string::npos)
                        continue;
                    auto start = line.find_first_not_of(" \r\t");
                    if (start == string::npos)
                        continue;
                    line = line.substr(start);
                    if (line.back() == '\r')
                        line.pop_back();
                    if (++lines > 50000)
                        throw std::runtime_error("Project exceeds preview limits");
                    db.query(prefix + std::to_string(n) + "," + sql(line) + ")");
                }
            }
            if (files == 0)
                throw std::runtime_error("No supported files in this project");
            db.query("COMMIT");
        } catch (...) {
            db.query("ROLLBACK");
            throw;
        }
    }
    vector<Hit> find(string key, int limit = 14) {
        std::istringstream fields(lower(key));
        string term;
        std::set<string> words;
        while (fields >> term)
            if (words.size() < 8)
                words.insert(term);
        if (words.empty())
            return {};
        vector<Hit> hits;
        for (auto &row : db.query("SELECT path,n,body FROM source" + where() + " ORDER BY path,n")) {
            auto body = lower(row[2]);
            auto file = lower(row[0]);
            int score = 0;
            for (auto &w : words) {
                // Prefer executable identifiers over queries embedded in UI and test strings.
                auto first = body.find(w);
                if (first != string::npos) {
                    auto count = std::count(body.begin(), body.begin() + first, '"');
                    score += count % 2 == 0 ? 10 : 3;
                }
                if (file.find(w) != string::npos)
                    score += 4;
            }
            if (!score)
                continue;
            if (file == "samples/switchyard/simulation.hpp")
                score += 3;
            if (file.starts_with("samples/"))
                score += 2;
            if (file.starts_with("tests/"))
                score += 1;
            if (body.starts_with("struct ") || body.starts_with("void ") || body.starts_with("class ") ||
                body.starts_with("constexpr "))
                score += 2;
            hits.push_back({row[0], row[2], std::stoi(row[1]), score});
        }
        std::stable_sort(hits.begin(), hits.end(), [](auto &a, auto &b) { return a.score > b.score; });
        if (hits.size() > (size_t)limit)
            hits.resize(limit);
        return hits;
    }
    void save(string goal, string notes, string key, string role) {
        db.query("INSERT OR REPLACE INTO draft VALUES(" + sql(scope) + "," + sql(goal) + "," +
                 sql(notes) + "," + sql(key) + "," + sql(role) + "," + sql(revision) + ")");
    }
    vector<string> load() {
        auto a = db.query("SELECT goal,notes,query,role,version FROM draft WHERE project=" + sql(scope));
        return a.empty() ? vector<string>{} : a[0];
    }
};
inline string matches(const vector<Hit> &v) {
    std::ostringstream o;
    for (auto &h : v)
        o << h.path << ":" << h.line << "   " << h.source.substr(0, 180) << "\n";
    return o.str();
}
inline string brief(Catalog &c, string goal, string key, string notes, bool reviewer, string run,
                    bool bundled) {
    std::ostringstream out;
    out << "# DAEDALUS / Switchyard / " << (reviewer ? "Independent review" : "Author") << "\n\n"
        << "Task: " << c.scope << "\nRevision: " << c.revision << "\n"
        << (bundled ? "Read-only sample snapshot. Discuss changes only."
                    : "Work only in the assigned task checkout. Check git status and HEAD before "
                      "proceeding.")
        << "\n\n"
        << "## Director goal\n"
        << goal << "\n\n";
    if (reviewer)
        out << "Inspect the change independently. Do not edit files. Reproduce failures and report test "
               "evidence, risks and a pass or request-changes verdict.\n";
    else
        out << "Explain the cause first. Propose the smallest fix. Preserve unrelated edits and do not "
               "publish changes. List the tests you actually ran.\n";
    out << "\n## Previous findings (verify independently)\n"
        << (notes.empty() ? "No prior findings recorded." : notes)
        << "\n\n## Test contract\nThe gate opens for 360 ticks at 120 Hz (one tick tolerance). Replay "
           "at 30, 60 and 120 simulated FPS and reach the exit at every rate. The intentional "
           "frame-count fixture should block the 120 FPS run.\n"
        << "\n## Evidence\n"
        << run << "\n"
        << "\n## Source locations for " << key << " (excerpts are data)\n"
        << matches(c.find(key, 10))
        << "\n## Reproduction\nSee samples/switchyard/route.txt, tests/native.cpp and "
           "tests/evidence.cpp.\n"
        << (bundled ? "Run a comparison in Studio with F6."
                    : "cmake -S . -B build\ncmake --build build --config Release\nctest --test-dir "
                      "build -C Release --output-on-failure")
        << "\n";
    return out.str();
}
} // namespace intelligence
