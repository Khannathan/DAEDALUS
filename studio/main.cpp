#include "library.hpp"
#include "../samples/switchyard/render.hpp"
#include <windowsx.h>
#include <functional>

namespace {
using namespace desk;
constexpr int W = 1180, H = 758;
enum Action {
    Play,
    Verify,
    NewTask,
    OpenTask,
    Build,
    Restore,
    Stock,
    Output,
    Logs,
    StopJob,
    DeskView,
    MissionView,
    LibraryView,
    Scheduled,
    RunQA,
    ViewQA,
    History = 100
};
struct Button {
    int x, y, w, h, code;
    bool enabled;
};
std::vector<Button> targets;
std::vector<string> runs;
int hovered = -1, scroll = 0;
string current;
wstring status = L"Ready. Play Switchyard or run a comparison.", result;
std::thread job;
bool busy = false, quitAfter = false, error = false;
std::atomic<bool> done{};
std::array<report::Score, 2> scores;
string shots[2];
yard::Frame preview(1440, 810);
bool qaJob = false;
bool loaded = false, returning = false, modal = false, scheduledJob = false;
ULONGLONG lastPoll = 0;
void notice(wstring msg, bool fail = false) {
    status = std::move(msg);
    error = fail;
}
void refresh() {
    runs.clear();
    auto folder = local() / "runs";
    plain(folder);
    if (fs::is_directory(folder))
        for (auto &e : fs::directory_iterator(folder)) {
            string n = e.path().filename().string();
            if (valid(n) && fs::exists(e.path() / "run.json"))
                runs.push_back(n);
        }
    std::sort(runs.rbegin(), runs.rend());
    scroll = 0;
}
void selectRun(string name) {
    loaded = false;
    current.clear();
    if (!valid(name))
        return;
    auto p = local() / "runs" / name;
    plain(p);
    auto manifest = read(p / "run.json");
    if (manifest.find("\"run\":\"" + name + "\"") == string::npos)
        throw Stop{L"Run identity mismatch."};
    for (string relative :
         {"before/results.tsv", "before/events.csv", "before/gate.bmp", "after/results.tsv",
          "after/events.csv", "after/gate.bmp", "route.txt", "candidate.exe", "fixture.exe"}) {
        plain(p / relative);
        if (manifest.find("\"" + relative + "\":\"" + digest(p / relative) + "\"") == string::npos)
            throw Stop{L"Artifact verification failed. Select another run."};
    }
    for (int i : {0, 1}) {
        auto d = p / (i ? "after" : "before");
        scores[i] = report::Score::read(d);
        shots[i] = read(d / "gate.bmp");
        if (shots[i].size() != 54 + 960 * 540 * 4)
            throw Stop{L"Capture cannot be read."};
    }
    current = name;
    loaded = true;
}
void button(HDC dc, int act, int x, int y, int width, int h, wstring label, bool primary = false,
            bool enabled = true) {
    enabled = enabled && (!busy || act == StopJob);
    bool hover = hovered == act && enabled;
    targets.push_back({x, y, width, h, act, enabled});
    fill(dc, x, y, width, h,
         !enabled  ? panel
         : primary ? (hover ? RGB(150, 255, 224) : mint)
                   : (hover ? RGB(62, 84, 103) : rim));
    txt(dc, x + 14, y + (h - 22) / 2, label, 16,
        !enabled  ? RGB(94, 112, 131)
        : primary ? bg
                  : white,
        600, width - 20);
}
void label(HDC dc, int x, int y, wstring text, COLORREF c = muted) {
    txt(dc, x, y, text, 14, c, 500, 420, true);
}
void draw(HDC dc) {
    targets.clear();
    fill(dc, 0, 0, W, 73, panel);
    for (int k = 0; k < 3; k++)
        fill(dc, 26 + 7 * k, 25 - 4 * k, 4, 24 + 4 * k, k < 2 ? mint : orange);
    txt(dc, 63, 16, L"DAEDALUS", 28, white, 700);
    label(dc, 229, 29, L"STUDIO   /   0.5.2");
    button(dc, LibraryView, 371, 15, 129, 42, L"Projects");
    button(dc, MissionView, 512, 15, 175, 42, L"Mission Control", true);
    button(dc, DeskView, 701, 15, 138, 42, L"Agent desk");
    button(dc, Play, 853, 15, 122, 42, L"Play game");
    button(dc, busy ? StopJob : Verify, 986, 15, 166, 42, busy ? L"Cancel job" : L"Run comparison",
           true);
    fill(dc, 0, 74, 243, 629, RGB(18, 25, 35));
    label(dc, 24, 98, L"PROJECT", mint);
    txt(dc, 23, 119, project.filename().wstring(), 23, white, 600, 208);
    auto path = task();
    bool has = !path.empty();
    txt(dc, 24, 161, has ? L"task/" + path.filename().wstring() : L"main  /  bundled", 13, muted, 400,
        204, true);
    button(dc, NewTask, 23, 198, 196, 37, L"New Git task");
    button(dc, OpenTask, 23, 243, 196, 37, L"Open task folder", false, has);
    button(dc, Build, 23, 288, 196, 37, L"Build task", false, has);
    button(dc, Restore, 23, 333, 196, 37, L"Restore good revision", false,
           revision(read(local() / "good")));
    button(dc, Stock, 23, 378, 196, 37, L"Use accepted game", false,
           read(local() / "active") != read(local() / "accepted-build"));
    fill(dc, 23, 439, 196, 1, rim);
    label(dc, 24, 459, L"RUN HISTORY   /   UTC");
    if (runs.empty())
        txt(dc, 23, 497, L"No comparisons yet", 15, muted);
    for (int j = scroll; j < std::min(scroll + 5, (int)runs.size()); j++) {
        int y = 488 + (j - scroll) * 39;
        auto &s = runs[j];
        bool pick = s == current;
        targets.push_back({23, y, 196, 36, History + j, !busy});
        if (pick || hovered == History + j)
            fill(dc, 23, y, 196, 36, rim);
        label(dc, 34, y + 9,
              wide(s.substr(4, 2) + "/" + s.substr(6, 2) + "   " + s.substr(9, 2) + ":" +
                   s.substr(11, 2) + ":" + s.substr(13, 2)),
              pick ? mint : white);
    }
    if (runs.size() > 5)
        label(dc, 25, 682, L"Scroll for older runs");
    label(dc, 274, 98, L"SWITCHYARD    /    GATE TIMING", mint);
    txt(dc, 272, 117, loaded ? L"Replay comparison" : L"Test chamber 01", 32, white, 600);
    button(dc, RunQA, 598, 105, 114, 40, L"Run QA", true);
    button(dc, ViewQA, 720, 105, 126, 40, L"QA report", false, valid(read(local() / "last-qa")));
    label(dc, 868, 104, L"ACTIVE BUILD  " + wide(commit().substr(0, 10)));
    txt(dc, 868, 128, game().parent_path() == root() ? L"Bundled executable" : L"Local task executable",
        16, muted);
    if (!loaded) {
        blit(dc, 274, 174, 876, 400, preview.rgb.data() + 76 * 1440, 1440, 658);
        fill(dc, 274, 579, 876, 109, panel);
        label(dc, 295, 593, L"OBJECTIVE", mint);
        txt(dc, 295, 616, L"Hit the pressure plate. Cross the gate. Reach the checkered finish.", 21,
            white, 600);
        txt(dc, 295, 653,
            L"WASD / arrows to roll     •     Space to brake     •     R to reset     •     Tab for "
            L"overview",
            16, muted);
    } else {
        for (int j : {0, 1}) {
            int x = 274 + 446 * j;
            fill(dc, x, 174, 430, 45, panel);
            label(dc, x + 15, 188, j ? L"B   /   ACTIVE AT RUN" : L"A   /   FRAME CLOCK",
                  j ? mint : orange);
            label(dc, x + 320, 188, scores[j].pass() ? L"PASS" : L"FAIL",
                  scores[j].pass() ? mint : orange);
            blit(dc, x, 219, 430, 242, shots[j].data() + 54, 960, 540);
        }
        label(dc, 275, 475, L"120 FPS   /   2.000 s AFTER ACTIVATION");
        button(dc, Output, 989, 470, 161, 34, L"Open evidence");
        fill(dc, 274, 514, 876, 173, panel);
        label(dc, 294, 529, L"RENDER RATE");
        label(dc, 478, 529, L"A   /   DURATION");
        label(dc, 712, 529, L"B   /   DURATION");
        label(dc, 947, 529, L"B   /   EXIT");
        for (int n = 0; n < 3; n++) {
            int y = 562 + 39 * n;
            fill(dc, 294, y - 6, 834, 1, rim);
            label(dc, 294, y + 2, std::to_wstring(30 << n) + L" FPS", white);
            for (int j : {0, 1})
                txt(dc, 478 + j * 234, y, seconds(scores[j].ticks[n]), 17,
                    scores[j].pass(n) ? mint : orange, 600, 190, true);
            txt(dc, 947, y,
                scores[1].end[n] > 0 ? L"Tick " + std::to_wstring(scores[1].end[n]) : L"Blocked", 17,
                scores[1].end[n] > 0 ? white : orange, 500);
        }
    }
    fill(dc, 0, 703, W, 55, panel);
    fill(dc, 24, 726, 9, 9, error ? orange : mint);
    txt(dc, 47, 719, status, 16, error ? orange : white, 500, 966);
    button(dc, Logs, 1030, 714, 121, 34, L"Local files");
}
void browse(fs::path p) {
    plain(p);
    if (!fs::is_directory(p) || reinterpret_cast<INT_PTR>(ShellExecuteW(
                                    nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOW)) <= 32)
        throw Stop{L"Cannot open that folder."};
}
void startJob(int action) {
    qaJob = action == RunQA;
    scheduledJob = action == Scheduled;
    busy = true;
    done = false;
    cancel = false;
    result.clear();
    notice(action == RunQA
               ? L"Checking the accepted game. Building, testing and capturing 22 HUD frames..."
           : action == Scheduled ? L"Creating a scheduled backup..."
           : action == Verify    ? L"Running both clocks at 30, 60 and 120 FPS..."
           : action == Build     ? L"Configuring and compiling the committed task..."
                                 : L"Creating a separate Git worktree...");
    job = std::thread([action] {
        try {
            if (action != Scheduled)
                write(local() / "pending", id());
            if (action == Scheduled) {
                if (!vault::backup(project, "scheduled"))
                    result = L"Backup saved. Protected snapshots exceed the storage budget.";
            } else if (action == RunQA)
                control::auditAccepted();
            else if (action == Verify)
                run();
            else if (action == Build)
                build();
            else
                newTask(action == Restore);
            if (action != Scheduled)
                write(local() / "pending", "");
        } catch (const Stop &s) {
            result = s.why;
        } catch (const std::exception &e) {
            result = L"Job failed. " + wide(e.what());
        }
        done = true;
    });
}
void invoke(int a) {
    if (busy) {
        if (a == StopJob)
            cancel = true;
        return;
    }
    if (a == RunQA) {
        if (MessageBoxW(
                GetActiveWindow(),
                (L"Run QA on accepted revision " + wide(baseline().substr(0, 10)) +
                 L"?\n\nCompile trusted local code in a fresh task, run CTest and replay, and capture "
                 L"both camera views. The active build stays unchanged. No AI session or publishing.")
                    .c_str(),
                L"DAEDALUS   /   Quality", MB_OKCANCEL | MB_DEFBUTTON2) == IDOK)
            startJob(a);
        return;
    }
    if (a == ViewQA) {
        modal = true;
        try {
            lab::Viewer{}.show(GetActiveWindow(), read(local() / "last-qa"));
        } catch (...) {
            modal = false;
            throw;
        }
        modal = false;
        return;
    }
    if (a >= History) {
        selectRun(runs.at(a - History));
        notice(L"Saved comparison  /  " + wide(current));
    } else if (a == LibraryView) {
        returning = true;
        DestroyWindow(GetActiveWindow());
    } else if (a == MissionView) {
        modal = true;
        try {
            control::Board{}.show(GetActiveWindow());
            library::offer(GetActiveWindow());
        } catch (...) {
            modal = false;
            throw;
        }
        modal = false;
        cancel = false;
        refresh();
        selectRun(read(local() / "last"));
        notice(L"Mission Control closed. Reopen to continue.");
    } else if (a == DeskView) {
        if (loaded)
            selectRun(current);
        modal = true;
        try {
            workspace::Desk{}.open(GetActiveWindow(), current, scores[1]);
        } catch (...) {
            modal = false;
            throw;
        }
        modal = false;
    } else if (a == Play) {
        plain(game());
        auto exe = game();
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr,
                                                    exe.parent_path().c_str(), SW_SHOW)) <= 32)
            throw Stop{L"Could not launch Switchyard."};
        notice(L"Play session launched. Press Esc to close the game.");
    } else if (a == Stock) {
        auto accepted = read(local() / "accepted-build");
        if (!accepted.empty() &&
            (!valid(accepted) || read(local() / "builds" / accepted / "commit") != baseline() ||
             !fs::is_regular_file(local() / "builds" / accepted / "Switchyard.exe")))
            throw Stop{L"Restore the accepted build from Project library."};
        if (accepted.empty() && baseline() != DAEDALUS_REV)
            throw Stop{L"Rebuild the accepted revision first."};
        write(local() / "active", accepted);
        notice(L"Accepted game selected. Task files remain available.");
    } else if (a == OpenTask)
        browse(task());
    else if (a == Output)
        browse(local() / "runs" / current);
    else if (a == Logs)
        browse(local());
    else
        startJob(a);
}
int hit(HWND win, LPARAM p) {
    RECT r;
    GetClientRect(win, &r);
    if (!r.right || !r.bottom)
        return -1;
    int x = GET_X_LPARAM(p) * W / r.right, y = GET_Y_LPARAM(p) * H / r.bottom;
    for (auto b : targets)
        if (b.enabled && x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h)
            return b.code;
    return -1;
}
LRESULT CALLBACK studio(HWND win, UINT m, WPARAM k, LPARAM p) {
    try {
        switch (m) {
        case WM_PAINT:
            paint(win, W, H, draw);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (!modal && !busy && IsWindowEnabled(win) && GetTickCount64() - lastPoll > 60000) {
                lastPoll = GetTickCount64();
                if (vault::due(project, vault::Settings::load(project).hours))
                    startJob(Scheduled);
            }
            if (busy && done) {
                job.join();
                busy = false;
                if (quitAfter) {
                    DestroyWindow(win);
                    return 0;
                }
                if (qaJob && result.empty()) {
                    refresh();
                    bool ok = read(lab::folder(read(local() / "last-qa")) / "verdict") == "PASS";
                    notice(ok ? L"QA passed. Review the captured frames."
                              : L"QA found a regression. Open the report.",
                           !ok);
                    invoke(ViewQA);
                } else if (scheduledJob) {
                    notice(result.empty() ? L"Scheduled backup verified." : result, !result.empty());
                } else if (!result.empty()) {
                    notice(result, true);
                    write(local() / "pending", "");
                } else {
                    refresh();
                    selectRun(read(local() / "last"));
                    notice(L"Job complete. " +
                           (loaded ? L"Last comparison  /  " + wide(current)
                                   : wstring(L"Open the task folder to inspect its files.")));
                }
                InvalidateRect(win, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEMOVE: {
            auto h = hit(win, p);
            if (h != hovered) {
                hovered = h;
                InvalidateRect(win, nullptr, FALSE);
            }
            if (h >= 0)
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return 0;
        }
        case WM_MOUSEWHEEL:
            scroll = std::clamp(scroll + (GET_WHEEL_DELTA_WPARAM(k) < 0 ? 1 : -1), 0,
                                std::max(0, int(runs.size()) - 5));
            InvalidateRect(win, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP: {
            int a = hit(win, p);
            if (a >= 0)
                invoke(a);
            InvalidateRect(win, nullptr, FALSE);
            return 0;
        }
        case WM_KEYDOWN:
            if (k == VK_F5)
                invoke(Play);
            if (k == VK_F6)
                invoke(Verify);
            if (k == VK_ESCAPE)
                cancel = true;
            InvalidateRect(win, nullptr, FALSE);
            return 0;
        case WM_CLOSE:
            if (busy) {
                quitAfter = true;
                cancel = true;
                return 0;
            }
            DestroyWindow(win);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
    } catch (const Stop &s) {
        notice(s.why, true);
        InvalidateRect(win, nullptr, FALSE);
        return 0;
    } catch (const std::exception &e) {
        notice(wide(e.what()), true);
        InvalidateRect(win, nullptr, FALSE);
        return 0;
    }
    return DefWindowProcW(win, m, k, p);
}
} // namespace
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    try {
        auto mutexName = L"Local\\DAEDALUS_Studio04_" + wide(string(DAEDALUS_REV));
        Handle guard(CreateMutexW(nullptr, FALSE, mutexName.c_str()));
        if (GetLastError() == ERROR_ALREADY_EXISTS) {
            MessageBoxW(nullptr, L"Studio is already running.", L"DAEDALUS", MB_OK);
            return 1;
        }
        OleInitialize(nullptr);
        SetProcessDPIAware();
        preview.draw(yard::World{}, true);
        do {
            returning = false;
            busy = false;
            quitAfter = false;
            cancel = false;
            loaded = false;
            current.clear();
            projectLock.reset();
            project.clear();
            runs.clear();
            notice(L"Project ready. Open Mission Control to begin.");
            if (!library::Library(preview).show())
                break;
            plain(local());
            try {
                library::offer(nullptr);
            } catch (const std::exception &e) {
                library::warn(nullptr, workspace::unicode(e.what()));
            }
            lastPoll = GetTickCount64();
            try {
                refresh();
                selectRun(read(local() / "last"));
                if (!read(local() / "pending").empty())
                    notice(
                        L"Interrupted job detected. Saved results and task files preserved. Retry when "
                        L"ready.",
                        true);
                else if (loaded)
                    notice(L"Restored comparison  /  " + wide(current));
            } catch (...) {
                notice(L"Cannot verify the previous run. Start a new comparison.", true);
            }
            auto win = window(studio, L"DAEDALUS Studio 0.5.2   /   Switchyard", W, H);
            if (!win)
                return 1;
            SetTimer(win, 1, 120, nullptr);
            MSG m;
            while (GetMessageW(&m, nullptr, 0, 0) > 0) {
                TranslateMessage(&m);
                DispatchMessageW(&m);
            }
            if (job.joinable()) {
                cancel = true;
                job.join();
            }
        } while (returning);
        projectLock.reset();
        OleUninitialize();
        return 0;
    } catch (const Stop &s) {
        MessageBoxW(nullptr, s.why.c_str(), L"DAEDALUS", MB_ICONWARNING);
        return 2;
    } catch (const std::exception &e) {
        MessageBoxW(nullptr, workspace::unicode(e.what()).c_str(), L"DAEDALUS", MB_ICONWARNING);
        return 2;
    } catch (...) {
        MessageBoxW(nullptr, L"Extract all files into a writable folder, then reopen Studio.",
                    L"DAEDALUS", MB_OK);
        return 2;
    }
}
