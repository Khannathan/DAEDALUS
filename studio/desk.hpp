#pragma once
#include "backend.hpp"
#include "index.hpp"
#include <memory>
namespace workspace {
using namespace desk;
using intelligence::Catalog;
inline string narrow(wstring w) {
    string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr),
             ' ');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
inline wstring unicode(const string &s) {
    wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0), L' ');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
inline wstring windowsLines(string s) {
    string r;
    for (char c : s) {
        if (c == '\r')
            continue;
        if (c == '\n')
            r += '\r';
        r += c;
    }
    return unicode(r);
}
inline string field(HWND w, int control) {
    HWND h = GetDlgItem(w, control);
    wstring s(GetWindowTextLengthW(h) + 1, L'\0');
    int n = GetWindowTextW(h, s.data(), int(s.size()));
    s.resize(n);
    return narrow(s);
}
inline fs::path client(bool codex) {
    DWORD n = GetEnvironmentVariableW(L"PATH", nullptr, 0);
    if (!n)
        return {};
    wstring path(n, L'\0');
    GetEnvironmentVariableW(L"PATH", path.data(), n);
    path.resize(n - 1);
    std::wistringstream in(path);
    wstring part;
    while (std::getline(in, part, L';')) {
        if (part.size() > 2 && part.front() == '"' && part.back() == '"')
            part = part.substr(1, part.size() - 2);
        fs::path dir(part);
        if (!dir.is_absolute() || part.starts_with(L"\\\\"))
            continue;
        auto app = dir / (codex ? L"codex.exe" : L"claude.exe");
        std::error_code ec;
        if (fs::is_regular_file(app, ec))
            return app;
    }
    return {};
}
inline void launch(HWND w, bool codex, const fs::path &folder) {
    auto exe = client(codex);
    if (exe.empty())
        throw Stop{L"No native executable on PATH. Copy the brief into your own client."};
    for (auto name : {L"OPENAI_API_KEY", L"CODEX_API_KEY", L"ANTHROPIC_API_KEY", L"ANTHROPIC_AUTH_TOKEN",
                      L"OPENAI_BASE_URL", L"ANTHROPIC_BASE_URL", L"CLAUDE_CODE_USE_BEDROCK",
                      L"CLAUDE_CODE_USE_VERTEX", L"CLAUDE_CODE_USE_FOUNDRY"}) {
        if (GetEnvironmentVariableW(name, nullptr, 0) > 0)
            throw Stop{L"An API or routing variable is set. Launch paused. Check your client settings "
                       L"manually."};
    }
    wstring msg = L"Open this client in the current task?\n\n" + exe.wstring() +
                  L"\n\nNo prompt is submitted by Studio. Verify the client and its subscription before "
                  L"pasting. Client settings can still enable paid usage.";
    if (MessageBoxW(w, msg.c_str(), L"Check client and billing mode",
                    MB_OKCANCEL | MB_ICONINFORMATION) != IDOK)
        return;
    std::vector<wchar_t> environment;
    for (auto key : {L"APPDATA", L"COMSPEC", L"HOME", L"HOMEDRIVE", L"HOMEPATH", L"LOCALAPPDATA", L"OS",
                     L"PATH", L"PATHEXT", L"ProgramData", L"ProgramFiles", L"SystemRoot", L"TEMP",
                     L"TMP", L"USERNAME", L"USERPROFILE", L"windir"}) {
        auto n = GetEnvironmentVariableW(key, nullptr, 0);
        if (!n)
            continue;
        wstring v(n, L'\0');
        if (GetEnvironmentVariableW(key, v.data(), n) != n - 1)
            continue;
        auto pair = wstring(key) + L"=" + v;
        environment.insert(environment.end(), pair.begin(), pair.end());
    }
    environment.push_back(0);
    auto command = quote(exe);
    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        CREATE_NEW_CONSOLE | CREATE_UNICODE_ENVIRONMENT, environment.data(),
                        folder.c_str(), &si, &pi))
        throw Stop{L"Could not open the client. Copy the brief manually."};
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
}
inline void clipboard(HWND w, const wstring &value) {
    auto bytes = (value.size() + 1) * sizeof(wchar_t);
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!block)
        throw Stop{L"Clipboard allocation failed."};
    void *mem = GlobalLock(block);
    if (!mem) {
        GlobalFree(block);
        throw Stop{L"Clipboard unavailable."};
    }
    memcpy(mem, value.c_str(), bytes);
    GlobalUnlock(block);
    if (!OpenClipboard(w)) {
        GlobalFree(block);
        throw Stop{L"Clipboard busy."};
    }
    bool ok = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, block);
    CloseClipboard();
    if (!ok) {
        GlobalFree(block);
        throw Stop{L"Cannot update clipboard."};
    }
}
struct Desk {
    fs::path folder, storage;
    bool bundled;
    string scope, evidence, runRevision;
    std::unique_ptr<Catalog> index;
    HWND w{};
    void say(const wstring &s) { SetDlgItemTextW(w, 215, s.c_str()); }
    void update(bool initial) {
        plain(folder);
        plain(storage);
        std::vector<string> paths;
        string rev = DAEDALUS_REV;
        if (bundled) {
            std::istringstream list(read(root() / "index-files.txt"));
            string line;
            while (std::getline(list, line)) {
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (!line.empty())
                    paths.push_back(line);
            }
        } else {
            cancel = false;
            auto sha = git(folder, L"rev-parse HEAD");
            if (!revision(sha))
                throw Stop{L"Cannot identify this checkout."};
            rev = sha;
            std::istringstream list(git(folder, L"ls-files -z"));
            string path;
            while (std::getline(list, path, '\0'))
                if (!path.empty())
                    paths.push_back(path);
            if (!git(folder, L"status --porcelain --untracked-files=no").empty())
                rev += " (working edits)";
        }
        auto next = std::make_unique<Catalog>(storage / "catalog.sqlite", scope, rev);
        next->refresh(folder, paths);
        auto previous = next->load();
        index = std::move(next);
        if (initial) {
            auto set = [&](int id, string s) { SetDlgItemTextW(w, id, windowsLines(s).c_str()); };
            set(202, previous.empty() ? "gate duration" : previous[2]);
            set(206, previous.empty() ? "Explain why the frame clock fails at 120 FPS. Identify the "
                                        "test and propose a regression check."
                                      : previous[0]);
            set(207, previous.empty() ? "" : previous[1]);
            CheckRadioButton(w, 208, 209, !previous.empty() && previous[3] == "reviewer" ? 209 : 208);
        }
        string key = field(w, 202), goal = field(w, 206), notes = field(w, 207);
        auto result = intelligence::matches(index->find(key));
        SetDlgItemTextW(
            w, 204,
            windowsLines(result.empty() ? "No matches. Try duration or World." : result).c_str());
        bool reviewer = IsDlgButtonChecked(w, 209) == BST_CHECKED;
        auto run = evidence.empty()     ? string("No selected run. Run F6 for evidence.")
                   : runRevision == rev ? evidence
                                        : "The selected run is from another revision. Rebuild and "
                                          "compare before drawing conclusions.";
        auto text = intelligence::brief(*index, goal, key, notes, reviewer, run, bundled);
        index->save(goal, notes, key, reviewer ? "reviewer" : "author");
        write(storage / (reviewer ? "reviewer.md" : "author.md"), text);
        SetDlgItemTextW(w, 211, windowsLines(text).c_str());
        auto title = wide(scope) + L"   /   " + wide(rev.substr(0, 9)) + L"   /   " +
                     std::to_wstring(index->files) + L" files   /   " + std::to_wstring(index->lines) +
                     L" lines";
        if (rev.size() > 40)
            title += L"   /   working edits";
        SetDlgItemTextW(w, 201, title.c_str());
        say(!previous.empty() && previous[4] != rev ? L"Revision changed. Recheck any previous findings."
            : bundled ? L"Bundled source. Use New Git task in Studio to enable interactive clients in a "
                        L"separate checkout."
                      : L"Saved locally. Copy the brief, open a client and paste it after checking the "
                        L"account.");
    }
    static INT_PTR CALLBACK proc(HWND h, UINT m, WPARAM k, LPARAM l) {
        if (m == WM_INITDIALOG)
            SetWindowLongPtrW(h, DWLP_USER, l);
        auto self = reinterpret_cast<Desk *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!self)
            return FALSE;
        try {
            if (m == WM_INITDIALOG) {
                self->w = h;
                auto a = client(true), b = client(false);
                SetDlgItemTextW(h, 205,
                                ((a.empty() ? wstring(L"Codex EXE missing") : L"Codex EXE found") +
                                 (b.empty() ? L"   /   Claude EXE missing" : L"   /   Claude EXE found"))
                                    .c_str());
                EnableWindow(GetDlgItem(h, 213), !a.empty() && !self->bundled);
                EnableWindow(GetDlgItem(h, 214), !b.empty() && !self->bundled);
                for (int n : {202, 206, 207})
                    SendDlgItemMessageW(h, n, EM_SETLIMITTEXT, n == 202 ? 100 : 2000, 0);
                self->update(true);
                return TRUE;
            }
            if (m == WM_COMMAND) {
                auto act = LOWORD(k);
                if (act == IDCANCEL) {
                    EndDialog(h, 0);
                    return TRUE;
                }
                if (HIWORD(k) != BN_CLICKED)
                    return FALSE;
                if (act == IDOK || act == 203 || act == 208 || act == 209 || act == 210 || act == 212) {
                    self->update(false);
                    if (act == 212) {
                        clipboard(h, unicode(field(h, 211)));
                        self->say(L"Brief copied. No message sent. Paste into the client you choose.");
                    }
                    if (act == IDOK)
                        EndDialog(h, 1);
                    return TRUE;
                }
                if (act == 213 || act == 214) {
                    plain(self->folder);
                    launch(h, act == 213, self->folder);
                    return TRUE;
                }
            }
        } catch (const Stop &e) {
            self->say(e.why);
        } catch (const std::exception &e) {
            self->say(wide(e.what()));
        }
        return FALSE;
    }
    void open(HWND parent, string run, report::Score score) {
        folder = task();
        bundled = folder.empty();
        if (bundled)
            folder = root() / "source";
        scope = bundled ? "switchyard-bundled" : folder.filename().string();
        storage = local() / "desk" / scope;
        plain(storage);
        fs::create_directories(storage);
        if (valid(run)) {
            auto record = read(local() / "runs" / run / "run.json");
            auto p = record.find("\"commit\":\"");
            if (p != string::npos) {
                runRevision = record.substr(p + 10, 40);
                evidence =
                    "Verified comparison " + run + " / after durations in ticks at 30, 60, 120 FPS: ";
                for (auto v : score.ticks)
                    evidence += std::to_string(v) + " ";
                evidence += score.pass() ? "(pass)" : "(fail)";
                evidence += ". Review before/events.csv and after/events.csv under the Studio evidence "
                            "folder local/runs/" +
                            run + ".";
            }
        }
        if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(200), parent, proc,
                            reinterpret_cast<LPARAM>(this)) == -1)
            throw Stop{L"Cannot open Agent desk."};
    }
};
} // namespace workspace
