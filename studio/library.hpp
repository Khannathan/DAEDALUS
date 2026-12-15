#pragma once
#include "control.hpp"
#include "../samples/switchyard/render.hpp"
#include <shlobj.h>
namespace library {
using namespace desk;
using vault::ensure;
using workspace::narrow;
using workspace::unicode;
using path = fs::path;
inline bool compatibleEngine(const path &folder) {
    auto label = vault::optional(folder / "REVISION.txt");
    return label.starts_with("DAEDALUS Studio 0.4.") || label.starts_with("DAEDALUS Studio 0.5.");
}
inline path home() {
    wchar_t buf[MAX_PATH];
    ensure(SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf)),
           "Cannot locate user data");
    auto p = path(buf) / "DAEDALUS" / "library-v1";
    fs::create_directories(p);
    return p;
}
inline path browseDir(HWND w, const wchar_t *label) {
    BROWSEINFOW b{};
    b.hwndOwner = w;
    b.lpszTitle = label;
    b.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    auto id = SHBrowseForFolderW(&b);
    if (!id)
        return {};
    wchar_t location[MAX_PATH] = {};
    bool ok = SHGetPathFromIDListW(id, location);
    CoTaskMemFree(id);
    ensure(ok, "Please choose a local folder.");
    return path(location);
}
inline bool yes(HWND w, wstring s) {
    return MessageBoxW(w, s.c_str(), L"DAEDALUS   /   Projects",
                       MB_ICONINFORMATION | MB_OKCANCEL | MB_DEFBUTTON2) == IDOK;
}
inline void warn(HWND h, wstring s) {
    MessageBoxW(h, s.c_str(), L"Project library", MB_ICONWARNING);
}
inline void text(HWND h, int n, wstring value) {
    SetDlgItemTextW(h, n, value.c_str());
}
inline wstring field(HWND h, int n) {
    return unicode(mission::trim(workspace::field(h, n)));
}
inline int choice(HWND h, int n) {
    return int(SendDlgItemMessageW(h, n, CB_GETCURSEL, 0, 0));
}
inline void options(HWND h, int n, std::initializer_list<const wchar_t *> names, int pick) {
    for (auto s : names)
        SendDlgItemMessageW(h, n, CB_ADDSTRING, 0, (LPARAM)s);
    SendDlgItemMessageW(h, n, CB_SETCURSEL, pick, 0);
}
inline path destination(HWND h) {
    auto name = field(h, 421);
    auto baseDir = path(field(h, 422));
    ensure(vault::safe(narrow(name)) && name.find(L'/') == wstring::npos && name.size() <= 48,
           "Use a short project name without slashes.");
    auto out = (baseDir / name).lexically_normal();
    vault::fresh(out);
    ensure(!vault::within(out, root()), "Choose a parent folder outside this installation.");
    return out;
}
inline bool repoName(string s) {
    auto n = s.find('/');
    return n != string::npos && n > 0 && n < s.size() - 1 && n == s.rfind('/') && s.size() < 160 &&
           s.find("..") == string::npos &&
           s.find_first_not_of(
               "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.\x2f") ==
               string::npos &&
           vault::safe(s);
}
inline void publish(HWND w, const path &p, string repo) {
    ensure(repoName(repo), "Enter owner/repository, without a URL or credentials.");
    auto s = vault::Settings::load(p);
    auto sha = vault::base(p / "local"), branch = "daedalus/" + s.uuid.substr(0, 12);
    auto url = "https://github.com/" + repo + ".git";
    if (!yes(w, L"Publish accepted revision " + unicode(sha) + L" and its complete Git ancestry to\n" +
                    unicode(url) + L"\nBranch " + unicode(branch) +
                    L"\n\nAnyone can read public repositories. Check the repository and tracked files "
                    L"first. This action uses your local Git credentials."))
        return;
    vault::gitAt(p / "local" / "source",
                 {"push", "--no-follow-tags", url, sha + ":refs/heads/" + branch});
    fs::remove(p / "offer-publish");
    MessageBoxW(w, L"Accepted branch published.", L"DAEDALUS", MB_OK);
}
struct Options {
    path p, out, defaultDir;
    wstring name;
    int panel;
    vault::Settings settings;
    static INT_PTR CALLBACK proc(HWND h, UINT msg, WPARAM k, LPARAM l) {
        if (msg == WM_INITDIALOG)
            SetWindowLongPtrW(h, DWLP_USER, l);
        auto a = reinterpret_cast<Options *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!a)
            return FALSE;
        try {
            auto &s = a->settings;
            if (msg == WM_INITDIALOG) {
                if (a->panel == 420) {
                    text(h, 421, a->name);
                    text(h, 422, a->defaultDir.wstring());
                } else {
                    options(h, 431, {L"After acceptance only", L"Every 4 hours", L"Daily", L"Weekly"},
                            s.hours == 0    ? 0
                            : s.hours == 4  ? 1
                            : s.hours == 24 ? 2
                                            : 3);
                    text(h, 432, std::to_wstring(s.keep));
                    text(h, 433, std::to_wstring(s.gb));
                    options(h, 434, {L"Local only", L"Manual", L"Ask after acceptance"}, s.policy);
                    text(h, 435, s.github == "-" ? L"" : unicode(s.github));
                    auto v = vault::optional(a->p / "preferred");
                    text(h, 437, v.empty() ? root().wstring() : unicode(v));
                }
                return TRUE;
            }
            if (msg != WM_COMMAND)
                return FALSE;
            int code = LOWORD(k);
            if (code == IDCANCEL) {
                EndDialog(h, 0);
                return TRUE;
            }
            if (code == 423 || code == 438) {
                auto dir = browseDir(h, code == 423 ? L"Choose the parent folder"
                                                    : L"Locate an installed 0.4 or 0.5 engine");
                if (!dir.empty())
                    text(h, code == 423 ? 422 : 437, dir.wstring());
                return TRUE;
            }
            if (code == 436) {
                ensure(choice(h, 434) != 0, "Publishing is disabled for this project.");
                publish(h, a->p, narrow(field(h, 435)));
                return TRUE;
            }
            if (code == IDOK) {
                if (a->panel == 420)
                    a->out = destination(h);
                else {
                    auto preferred = path(field(h, 437));
                    ensure(preferred.is_absolute() && fs::exists(preferred / "DAEDALUS.exe") &&
                               (fs::equivalent(preferred, root()) ||
                                compatibleEngine(preferred)),
                           "Choose a compatible 0.4 or 0.5 Studio folder.");
                    int hours[] = {0, 4, 24, 168};
                    s.hours = hours[choice(h, 431)];
                    s.keep = GetDlgItemInt(h, 432, nullptr, FALSE);
                    s.gb = GetDlgItemInt(h, 433, nullptr, FALSE);
                    s.github = narrow(field(h, 435));
                    s.policy = choice(h, 434);
                    ensure(s.keep >= 1 && s.keep <= 500 && s.gb >= 1 && s.gb <= 10000,
                           "Choose 1-500 copies and 1-10000 GiB.");
                    if (s.github.empty())
                        s.github = "-";
                    ensure((s.github == "-" && s.policy != 2) || repoName(s.github),
                           "Provide an owner/repository for publication prompts.");
                    s.save(a->p);
                    vault::put(a->p / "preferred", vault::utf(preferred));
                }
                EndDialog(h, IDOK);
                return TRUE;
            }
        } catch (const std::exception &e) {
            warn(h, unicode(e.what()));
        }
        return FALSE;
    }
    bool show(HWND h, int code) {
        panel = code;
        if (code == 430)
            settings = vault::Settings::load(p);
        return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(code), h, proc,
                               (LPARAM)this) == IDOK;
    }
};
inline void offer(HWND h) {
    if (project.empty() || !fs::exists(project / "offer-publish"))
        return;
    auto s = vault::Settings::load(project);
    if (s.policy == 2 && vault::get(project / "offer-publish") == baseline())
        publish(h, project, s.github);
    fs::remove(project / "offer-publish");
}
inline void rebuild(vault::Progress progress) {
    cancel = false;
    auto name = newTask(false, false);
    control::Runner r;
    r.key = name;
    r.tree = local() / "tasks" / name;
    r.dir = local() / "verification" / name;
    fs::create_directories(r.dir);
    r.publish = progress;
    auto rev = baseline();
    mission::State state{rev, rev, mission::Step::build};
    r.check(state);
    auto error = r.verify(state, true);
    if (!error.empty())
        throw std::runtime_error("Rebuild failed. See local/verification. " + error.substr(0, 350));
    fs::remove(project / "verify-on-open");
}
struct Library {
    HWND h{};
    std::vector<path> projects, snapshots;
    path current, last;
    bool validProject = false, working = false, opening = false;
    std::thread worker;
    std::atomic<bool> finished{};
    std::mutex gate;
    string progress, error, message;
    HBRUSH bgBrush = CreateSolidBrush(bg), card = CreateSolidBrush(panel);
    yard::Frame &preview;
    string thumb;
    explicit Library(yard::Frame &img) : preview(img) {}
    ~Library() {
        if (worker.joinable())
            worker.join();
        DeleteObject(bgBrush);
        DeleteObject(card);
    }
    void say(string s) {
        std::lock_guard g(gate);
        progress = s;
    }
    void status(wstring s) { text(h, 414, s); }
    void enable(int n, bool b) { EnableWindow(GetDlgItem(h, n), b); }
    int sel(int n) { return int(SendDlgItemMessageW(h, n, LB_GETCURSEL, 0, 0)); }
    void setIndex(int n, int value) { SendDlgItemMessageW(h, n, LB_SETCURSEL, value, 0); }
    void add(int n, wstring s) { SendDlgItemMessageW(h, n, LB_ADDSTRING, 0, (LPARAM)s.c_str()); }
    void remember(path p) {
        auto file = home() / "locations.txt";
        string list = vault::utf(p) + "\n";
        std::istringstream in(vault::optional(file));
        string line;
        while (std::getline(in, line))
            if (!line.empty() && vault::from(line) != p)
                list += line + "\n";
        vault::put(file, list);
    }
    void buttons() {
        bool chosen = sel(409) >= 0 && size_t(sel(409)) < snapshots.size();
        for (int n : {401, 402, 403, 404, 405, 409})
            enable(n, !working);
        for (int n : {407, 408, 410})
            enable(n, validProject && !working);
        enable(413, !current.empty() && !working);
        for (int n : {411, 412})
            enable(n, !working && chosen);
        text(h, 411,
             chosen && fs::exists(snapshots[sel(409)] / "protected") ? L"Unprotect" : L"Protect");
        InvalidateRect(h, nullptr, TRUE);
    }
    void details(int index = 0) {
        snapshots.clear();
        thumb.clear();
        validProject = false;
        SendDlgItemMessageW(h, 409, LB_RESETCONTENT, 0, 0);
        auto row = sel(401);
        if (row < 0 || size_t(row) >= projects.size()) {
            current.clear();
            text(h, 406,
                 L"SWITCHYARD\r\n\r\nBring your accepted 0.3 project forward or create a new project "
                 L"from the sample.");
            status(L"Choose Import 0.3 project to preserve your work. Your old installation stays in "
                   L"place.");
            buttons();
            return;
        }
        current = projects[row];
        status(current.wstring());
        try {
            snapshots = vault::list(current);
            for (const auto &dir : snapshots) {
                auto entry = dir.filename().wstring().substr(5, 15);
                try {
                    auto s = vault::Snapshot::load(dir, false);
                    entry += L"    " + unicode(s.kind) + L"    " + unicode(s.rev.substr(0, 10));
                    if (fs::exists(dir / "protected"))
                        entry += L"    * protected";
                } catch (...) {
                    entry += L"   damaged";
                }
                add(409, entry);
            }
            if (!snapshots.empty())
                setIndex(409, index);
            auto c = vault::Settings::load(current);
            auto data = current / "local";
            auto rev = vault::base(data);
            validProject = true;
            auto lastRun = read(data / "last");
            if (valid(lastRun)) {
                auto bmp = data / "runs" / lastRun / "after" / "gate.bmp";
                if (fs::is_regular_file(bmp) && fs::file_size(bmp) == 54 + 960 * 540 * 4)
                    thumb = read(bmp);
            }
            auto task = read(data / "mission");
            wstring desc = L"Accepted    " + unicode(rev.substr(0, 10)) + L"\r\nEngine       " +
                           unicode(c.engine.substr(0, 10));
            if (valid(task) && fs::exists(data / "missions" / task / "state")) {
                auto s = mission::State::decode(read(data / "missions" / task / "state"));
                desc +=
                    L"\r\nMission     " + wstring(s.step == mission::Step::accepted ? L"accepted"
                                                  : s.step == mission::Step::ready ? L"awaiting director"
                                                                                   : L"saved");
            }
            desc += L"\r\nBackups    " + std::to_wstring(snapshots.size()) + L" / " +
                    (c.hours ? std::to_wstring(c.hours) + L"h" : L"on accept");
            if (valid(lastRun))
                desc += L"\r\nLast run     " +
                        unicode(lastRun.substr(0, 8) + " " + lastRun.substr(9, 2) + ":" +
                                lastRun.substr(11, 2)) +
                        L" UTC";
            if (c.engine != DAEDALUS_REV)
                desc += L"\r\nDifferent engine build / backup and rebuild";
            else if (fs::exists(current / "verify-on-open"))
                desc += L"\r\nRebuild required";
            text(h, 406, desc);
            if (fs::exists(current / "retention-warning"))
                status(L"Protected backups exceed the current budget. Review Settings or move a copy to "
                       L"another drive.");
        } catch (const std::exception &e) {
            text(h, 406, L"Project needs attention. Restore a snapshot to a separate folder.");
            status(unicode(e.what()));
        }
        buttons();
    }
    void refresh() {
        projects.clear();
        SendDlgItemMessageW(h, 401, LB_RESETCONTENT, 0, 0);
        std::istringstream in(vault::optional(home() / "locations.txt"));
        string line;
        while (std::getline(in, line)) {
            auto p = vault::from(line);
            if (!p.is_absolute())
                continue;
            projects.push_back(p);
            add(401, p.filename().wstring());
        }
        if (!projects.empty())
            setIndex(401, 0);
        details();
    }
    path choose(wstring name) {
        Options o;
        o.name = name;
        o.defaultDir = projects.empty() ? path(L"C:\\DAEDALUS\\Projects") : projects[0].parent_path();
        if (!o.show(h, 420))
            return {};
        return o.out;
    }
    void launch(std::function<void(vault::Progress)> work) {
        ensure(!working, "Already running");
        working = true;
        opening = false;
        error.clear();
        message.clear();
        last.clear();
        finished = false;
        buttons();
        say("Checking local storage...");
        worker = std::thread([this, work] {
            try {
                work([this](string s) { say(s); });
            } catch (const Stop &s) {
                error = narrow(s.why);
            } catch (const std::exception &e) {
                error = e.what();
            } catch (...) {
                error = "Operation interrupted.";
            }
            finished = true;
        });
    }
    void open() {
        auto p = current;
        auto c = vault::Settings::load(p);
        auto preferred = vault::from(vault::optional(p / "preferred"));
        if (!preferred.empty() && fs::exists(preferred / "DAEDALUS.exe") &&
            !fs::equivalent(preferred, root()) &&
            compatibleEngine(preferred) &&
            vault::optional(preferred / "REVISION.txt").find(DAEDALUS_REV) == string::npos) {
            int pick =
                MessageBoxW(h,
                            (L"Open the preferred installed version?\n" + preferred.wstring() +
                             L"\n\nYes launches that installation. No uses the current version.")
                                .c_str(),
                            L"Engine selection", MB_YESNOCANCEL | MB_DEFBUTTON3 | MB_ICONQUESTION);
            if (pick == IDCANCEL)
                return;
            if (pick == IDYES) {
                remember(p);
                ensure(reinterpret_cast<INT_PTR>(
                           ShellExecuteW(h, L"open", (preferred / "DAEDALUS.exe").c_str(), nullptr,
                                         preferred.c_str(), SW_SHOW)) > 32,
                       "Launch failed.");
                EndDialog(h, IDCANCEL);
                return;
            }
        }
        bool upgrade = c.engine != DAEDALUS_REV;
        if ((upgrade || fs::exists(p / "verify-on-open")) &&
            !yes(h, L"Rebuild accepted revision " + unicode(vault::base(p / "local").substr(0, 10)) +
                        L" and run its checks?\n\nOnly continue with a trusted local project. CMake, "
                        L"Git and native builds run with your Windows permissions. This can take "
                        L"several minutes. No AI session will start."))
            return;
        launch([this, p, c, upgrade](vault::Progress report) mutable {
            projectLock = std::make_unique<vault::Lock>(p / "project.lock");
            project = p;
            report("Checking repository and worktree links");
            vault::scan(local(), false);
            vault::finishDecision(local());
            vault::checkProject(p);
            vault::settleBackup(p);
            if (upgrade) {
                vault::backup(p, "upgrade", true, report);
                vault::put(p / "verify-on-open", baseline());
            }
            if (fs::exists(p / "verify-on-open")) {
                report("Rebuilding the accepted source in a clean task");
                rebuild(report);
            }
            if (upgrade) {
                c.engine = DAEDALUS_REV;
                c.save(p);
            }
            if (vault::due(p, c.hours))
                vault::backup(p, "scheduled", false, report);
            remember(p);
            opening = true;
        });
    }
    void importOld() {
        auto src = browseDir(h, L"Select the extracted 0.3 folder containing DAEDALUS.exe and local");
        if (src.empty())
            return;
        auto data = src / "local";
        ensure(fs::exists(src / "DAEDALUS.exe") && fs::exists(data / "source/.git"),
               "Choose the 0.3 installation with its local directory. Do not select the ZIP or source.");
        HANDLE old = OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\DAEDALUS_Studio03");
        if (old) {
            CloseHandle(old);
            throw std::runtime_error("Close Studio 0.3 before importing.");
        }
        auto rev = vault::base(data);
        auto dst = choose(L"Switchyard");
        if (dst.empty())
            return;
        ensure(!vault::within(dst, src), "Select a location outside the old installation.");
        for (auto &p : projects)
            if (vault::optional(p / "import-key") == vault::utf(src) + "\n" + rev) {
                warn(h, L"This revision is already imported. Open " + p.wstring() +
                            L" or restore a backup.");
                return;
            }
        auto inventory = vault::scan(data, false);
        auto mb = (vault::sizeOf(inventory) + 1048575) / 1048576;
        auto brief =
            L"Accepted revision    " + unicode(rev) + L"\nLatest mission    " +
            unicode(read(data / "mission")) + L"\nItems    " + std::to_wstring(inventory.size()) +
            L"    /    " + std::to_wstring(mb) + L" MiB\nCopy and backup need about " +
            std::to_wstring(mb * 2 + 16) + L" MiB plus build space.\n\n" + dst.wstring() +
            L"\n\nClose all 0.3 tasks. All local files, including ignored files and private logs, will "
            L"be copied. Use a trusted local drive. Your old installation stays unchanged.";
        if (!yes(h, brief))
            return;
        launch([this, data, dst, rev, src](auto report) {
            vault::migrate(data, dst, DAEDALUS_REV, report);
            last = dst;
            vault::put(dst / "import-key", vault::utf(src) + "\n" + rev);
            message = "Import verified. Check Accepted, then select Open project to rebuild and test.";
        });
    }
    void restore(path snap) {
        if (snap.empty())
            return;
        auto s = vault::Snapshot::load(snap, false);
        auto out = choose(L"Recovered Switchyard");
        if (out.empty())
            return;
        if (!yes(h, L"Restore revision " + unicode(s.rev.substr(0, 10)) +
                        L" into a separate project?\n\n" + out.wstring() +
                        L"\n\nOnly restore trusted backups. Current projects stay intact."))
            return;
        launch([this, snap, out](auto report) {
            vault::recover(snap, out, DAEDALUS_REV, report);
            last = out;
            message = "Restored to a new project. Open to verify the accepted build.";
        });
    }
    void action(int code, int event) {
        if (working)
            return;
        if (code == IDCANCEL) {
            EndDialog(h, IDCANCEL);
            return;
        }
        if (code == 401 && event == LBN_SELCHANGE) {
            details();
            return;
        }
        if (code == 409 && event == LBN_SELCHANGE) {
            buttons();
            return;
        }
        if (event != BN_CLICKED)
            return;
        if (code == 416) {
            auto exe = root() / "Viewport.exe";
            ensure(fs::is_regular_file(exe), "Viewport.exe is absent. Use the Vulkan preview package.");
            ensure(INT_PTR(ShellExecuteW(h, L"open", exe.c_str(), nullptr, root().c_str(), SW_SHOWNORMAL)) > 32,
                   "Could not start Viewport.exe");
            return;
        }
        if (code == 402) {
            auto p = choose(L"New Switchyard");
            if (p.empty())
                return;
            launch([this, p](auto report) {
                vault::create(root() / "DAEDALUS.bundle", p, DAEDALUS_REV, report);
                last = p;
                message = "New project ready. Choose Open project.";
            });
            return;
        }
        if (code == 403) {
            auto p = browseDir(h, L"Choose a project containing project.dls");
            if (p.empty())
                return;
            vault::Settings::load(p);
            remember(p);
            refresh();
            return;
        }
        if (code == 404) {
            importOld();
            return;
        }
        if (code == 405) {
            restore(browseDir(h, L"Choose a save- folder containing manifest, seal and files"));
            return;
        }
        if (code == 412 && sel(409) >= 0) {
            restore(snapshots.at(sel(409)));
            return;
        }
        if (code == 413) {
            auto p = sel(409) >= 0 ? snapshots.at(sel(409)) : current;
            ShellExecuteW(h, L"open", p.c_str(), nullptr, nullptr, SW_SHOW);
            return;
        }
        if (!validProject)
            return;
        if (code == 407) {
            open();
            return;
        }
        if (code == 408) {
            vault::Lock lock(current / "project.lock");
            Options o;
            o.p = current;
            if (o.show(h, 430))
                details();
        }
        if (code == 410)
            launch([this, p = current](auto report) {
                vault::Lock lock(p / "project.lock");
                vault::checkProject(p);
                auto ok = vault::backup(p, "manual", false, report);
                message = ok ? "Verified manual backup saved. Select Protect to keep it permanently."
                             : "Backup saved. Protected copies exceed the configured limit.";
            });
        if (code == 411 && sel(409) >= 0) {
            vault::Lock lock(current / "project.lock");
            auto flag = snapshots.at(sel(409)) / "protected";
            if (fs::exists(flag)) {
                if (yes(h, L"Allow the backup policy to retire this copy when limits are exceeded?"))
                    fs::remove(flag);
            } else
                vault::put(flag, "milestone");
            details(sel(409));
        }
    }
    RECT rect(int x, int y, int w, int k) {
        RECT r{x, y, x + w, y + k};
        MapDialogRect(h, &r);
        return r;
    }
    void paint(HDC dc) {
        auto title = [&](int x, int y, int w, wstring str, int sz, COLORREF c) {
            auto r = rect(x, y, w, sz);
            txt(dc, r.left, r.top, str, r.bottom - r.top, c, 600, r.right - r.left);
        };
        auto bar = rect(0, 0, 603, 41);
        fill(dc, 0, 0, bar.right, bar.bottom, panel);
        fill(dc, 0, 0, 6, bar.bottom, mint);
        title(15, 9, 192, L"Project library", 16, white);
        title(215, 14, 242, L"DAEDALUS    /    0.5.1    +    MERIDIAN", 9, mint);
        auto split = rect(202, 52, 1, 260);
        fill(dc, split.left, split.top, 1, split.bottom - split.top, rim);
        auto img = rect(214, 52, 156, 115);
        if (thumb.empty())
            blit(dc, img.left, img.top, img.right - img.left, img.bottom - img.top, preview.rgb.data(),
                 1440, 810);
        else
            blit(dc, img.left, img.top, img.right - img.left, img.bottom - img.top, thumb.data() + 54,
                 960, 540);
        auto r = rect(15, 323, 569, 1);
        fill(dc, r.left, r.top, r.right - r.left, 1, rim);
    }
    void button(DRAWITEMSTRUCT &b) {
        auto dc = b.hDC;
        auto r = b.rcItem;
        bool disabled = b.itemState & ODS_DISABLED;
        bool primary = (b.CtlID == 416 || b.CtlID == 407 || (!validProject && b.CtlID == 404));
        fill(dc, 0, 0, r.right, r.bottom,
             disabled                     ? panel
             : b.itemState & ODS_SELECTED ? amber
             : primary                    ? mint
                                          : rim);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, disabled ? muted : primary ? bg : white);
        wchar_t buf[90];
        GetWindowTextW(b.hwndItem, buf, 90);
        DrawTextW(dc, buf, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (b.itemState & ODS_FOCUS)
            DrawFocusRect(dc, &r);
    }
    void tick() {
        if (!working)
            return;
        {
            std::lock_guard g(gate);
            status(unicode(progress));
        }
        if (!finished)
            return;
        worker.join();
        working = false;
        if (opening) {
            EndDialog(h, IDOK);
            return;
        }
        projectLock.reset();
        project.clear();
        if (!last.empty())
            remember(last);
        refresh();
        if (!error.empty()) {
            status(unicode(error));
            warn(h, unicode(error));
        } else if (!message.empty())
            status(unicode(message));
    }
    static INT_PTR CALLBACK proc(HWND h, UINT msg, WPARAM k, LPARAM l) {
        if (msg == WM_INITDIALOG)
            SetWindowLongPtrW(h, DWLP_USER, l);
        auto self = reinterpret_cast<Library *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!self)
            return FALSE;
        try {
            switch (msg) {
            case WM_INITDIALOG:
                self->h = h;
                self->refresh();
                SetTimer(h, 2, 180, nullptr);
                return TRUE;
            case WM_TIMER:
                self->tick();
                return TRUE;
            case WM_COMMAND:
                self->action(LOWORD(k), HIWORD(k));
                return TRUE;
            case WM_CLOSE:
                self->action(IDCANCEL, 0);
                return TRUE;
            case WM_CTLCOLORDLG:
                return (INT_PTR)self->bgBrush;
            case WM_CTLCOLORLISTBOX:
                SetBkColor(HDC(k), panel);
                SetTextColor(HDC(k), white);
                return (INT_PTR)self->card;
            case WM_CTLCOLORSTATIC:
                SetBkColor(HDC(k), bg);
                SetTextColor(HDC(k), HWND(l) == GetDlgItem(h, 414) ? mint : muted);
                return (INT_PTR)self->bgBrush;
            case WM_DRAWITEM:
                self->button(*(DRAWITEMSTRUCT *)l);
                return TRUE;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                auto dc = BeginPaint(h, &ps);
                self->paint(dc);
                EndPaint(h, &ps);
                return TRUE;
            }
            }
        } catch (const Stop &s) {
            warn(h, s.why);
        } catch (const std::exception &e) {
            warn(h, unicode(e.what()));
        }
        return FALSE;
    }
    bool show() {
        auto outcome = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(400), nullptr, proc,
                                       (LPARAM)this);
        ensure(outcome != -1, "Project library resource missing.");
        return outcome == IDOK;
    }
};
} // namespace library
