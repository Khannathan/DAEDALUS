#pragma once
#include "runner.hpp"
#include "viewer.hpp"
#include <thread>
namespace control {
struct Board {
    HWND win{};
    Runner r;
    State state;
    std::thread worker;
    std::mutex lock;
    string activity, issue, display;
    bool running = false, open = false;
    std::atomic<bool> ended{};
    std::atomic<int> stage{-1};
    HBRUSH base = CreateSolidBrush(bg), edit = CreateSolidBrush(panel);
    ~Board() {
        if (worker.joinable()) {
            cancel = true;
            worker.join();
        }
        DeleteObject(base);
        DeleteObject(edit);
    }
    HWND item(int id) { return GetDlgItem(win, id); }
    void text(int id, wstring s) { SetWindowTextW(item(id), s.c_str()); }
    int choice(int id) { return int(SendMessageW(item(id), CB_GETCURSEL, 0, 0)); }
    void select(int id, int n) { SendMessageW(item(id), CB_SETCURSEL, n, 0); }
    void choices(int id, std::initializer_list<const wchar_t *> names, int n = 0) {
        for (auto name : names)
            SendMessageW(item(id), CB_ADDSTRING, 0, (LPARAM)name);
        select(id, n);
    }
    void enable(int id, bool ok) { EnableWindow(item(id), ok); }
    void buttons() {
        auto ready = open && !running && state.step == Step::ready;
        auto closed =
            open && !running && (state.step == Step::accepted || state.step == Step::blocked || ready);
        SendMessageW(item(301), EM_SETREADONLY, running || open, 0);
        for (int i = 302; i <= 304; ++i)
            enable(i, !open && !running);
        text(306, open ? L"Archive" : L"Rehearse");
        enable(306, !running && (!open || state.step != Step::accepted));
        text(307, running  ? L"Stop mission"
                  : closed ? L"New objective"
                  : open   ? L"Resume"
                           : L"Start mission");
        enable(310, !running);
        enable(315, !running && open && valid(read(r.dir / "qa-run")));
        enable(311, open && !running && fs::exists(r.dir / "changes.diff"));
        enable(312, ready);
        enable(313, ready && !state.demo);
        ShowWindow(item(314), ready && !state.demo ? SW_SHOW : SW_HIDE);
        enable(314, ready && !state.demo && state.repairs < state.budget);
        if (running)
            text(305,
                 L"Mission running. Stop ends the current process. Completed stages are kept locally.");
        else if (!open)
            text(305, L"Rehearse uses a scripted edit and review with real local builds. No AI usage. "
                      L"Live runs need both signed-in clients.");
        else
            text(305,
                 unicode(string(state.demo ? "REHEARSAL / scripted roles"
                                           : "LIVE / " + provider(state.codex) + " writes") +
                         "\r\n" +
                         (state.demo ? "No approval possible" : provider(!state.codex) + " reviews") +
                         "\r\nCorrections " + std::to_string(state.repairs) + " / " +
                         std::to_string(state.budget) + "    " + state.tip.substr(0, 9)));
        text(309,
             running                     ? L"Working locally   /   see activity for progress"
             : !open                     ? L"Ready   /   no changes to your accepted version"
             : state.step == Step::ready ? (state.demo ? L"Rehearsal complete. Select New objective."
                                                       : L"Review passed. Check the diff and playtest.")
             : state.step == Step::accepted ? L"Accepted locally. Next mission builds on this version."
             : state.step == Step::blocked  ? L"Correction limit reached. Inspect the mission files."
                                            : L"Paused. Resume continues at the saved stage.");
        InvalidateRect(win, nullptr, TRUE);
    }
    void showLog() {
        string s;
        {
            std::lock_guard g(lock);
            s = activity;
        }
        if (display == s)
            return;
        display = s;
        text(308, workspace::windowsLines(s));
        auto length = GetWindowTextLengthW(item(308));
        SendMessageW(item(308), EM_SETSEL, length, length);
        SendMessageW(item(308), EM_SCROLLCARET, 0, 0);
        InvalidateRect(win, nullptr, FALSE);
    }
    void restore() {
        viewing = false;
        text(311, L"View diff");
        display.clear();
        auto name = read(local() / "mission");
        open = valid(name);
        if (open) {
            r.attach(name);
            state = State::decode(checkpoint(r.dir));
            activity = read(r.dir / "activity.log");
            text(301, workspace::windowsLines(r.goal));
            select(302, state.codex ? 0 : 1);
            select(303, state.budget);
            select(304, int(state.limits));
            stage = int(state.step);
            if (state.step == Step::blocked)
                stage = 1;
        } else {
            stage = -1;
            activity = "Ready for a Switchyard mission.\n\nBase  " + baseline().substr(0, 10) + "\n\n";
            activity +=
                workspace::client(true).empty() ? "Codex is missing from PATH.\n" : "Codex found.\n";
            activity += workspace::client(false).empty() ? "Claude Code is missing from PATH.\n"
                                                         : "Claude Code found.\n";
            activity += "\nStart with Rehearse to test your local build tools.\n\nLive objectives can "
                        "change the game HUD, simulation and rendering. Each accepted revision stays on "
                        "a local branch.";
            text(301, L"Change the closed gate hint after timeout to 'Return to the plate'. Preserve "
                      L"the initial hint, timer, warning, physics and all other labels. Test the exact "
                      L"new hint at closure.");
        }
        showLog();
        buttons();
    }
    bool confirm(wstring msg) {
        return MessageBoxW(win, msg.c_str(), L"DAEDALUS   /   Director approval",
                           MB_OKCANCEL | MB_ICONINFORMATION | MB_DEFBUTTON2) == IDOK;
    }
    void start(bool rehearsal) {
        auto objective = trim(workspace::field(win, 301));
        auto route = Route(choice(302));
        auto budget = choice(303);
        auto limits = Limits(choice(304));
        bool demo = open ? state.demo : rehearsal;
        if (!demo) {
            require(!objective.empty(), L"Enter an objective first.");
            checkRoutes();
            auto a = workspace::client(true), b = workspace::client(false);
            require(!a.empty() && !b.empty(), L"Both official clients must be on PATH.");
            if (!confirm(
                    L"Start live work?\n\nYour clients receive the goal, Switchyard source, relevant "
                    L"logs, QA measurements and diff. Screenshots stay local. The run uses your account "
                    L"limits. Check paid overage settings in "
                    L"both clients first.\n\nStudio will compile and run generated code under your "
                    L"Windows account. Only run trusted projects. Local commits only.\n\n" +
                    a.wstring() + L"\n" + b.wstring()))
                return;
        }
        if (!open && demo)
            objective = "Rehearsal / test a scripted HUD edit, local compilation, replay and review. No "
                        "AI calls.";
        if (!open) {
            display.clear();
            text(308, L"Preparing local Git task...");
            activity.clear();
            text(301, workspace::windowsLines(objective));
        }
        viewing = false;
        text(311, L"View diff");
        stage = open ? int(state.step) : 0;
        cancel = false;
        ended = false;
        issue.clear();
        running = true;
        buttons();
        worker = std::thread([this, objective, route, budget, limits, demo, resume = open]() {
            try {
                if (!resume)
                    state = r.create(objective, route, budget, limits, demo);
                else
                    r.note("Resuming at the saved stage");
                drive(state, r);
                if (state.step == Step::ready) {
                    stage = 3;
                    r.note(demo ? "Rehearsal complete. This is a simulated handoff."
                                : "Independent review passed. Waiting for your decision.");
                } else
                    r.note("Correction limit reached. No approval.");
            } catch (const Stop &e) {
                issue = narrow(e.why);
            } catch (const std::exception &e) {
                issue = e.what();
            } catch (...) {
                issue = "Unexpected interruption.";
            }
            if (!issue.empty() && !r.dir.empty())
                try {
                    r.note("Paused / " + issue);
                } catch (...) {
                }
            ended = true;
        });
    }
    void archive() {
        if (state.step != Step::accepted && !state.demo &&
            !confirm(L"Archive the current mission? Its files and branch will remain on disk. The next "
                     L"mission starts from the last accepted revision."))
            return;
        if (state.step != Step::accepted) {
            state.step = Step::archived;
            r.save(state);
        }
        write(local() / "mission", "");
        r.key.clear();
        r.dir.clear();
        select(302, 2);
        select(303, 3);
        select(304, 0);
        restore();
    }
    static INT_PTR CALLBACK feedbackProc(HWND h, UINT m, WPARAM k, LPARAM l) {
        if (m == WM_INITDIALOG) {
            SetWindowLongPtrW(h, DWLP_USER, l);
            SendDlgItemMessageW(h, 321, EM_SETLIMITTEXT, 2000, 0);
            return TRUE;
        }
        if (m == WM_COMMAND && LOWORD(k) == IDOK) {
            auto notes = trim(workspace::field(h, 321));
            if (notes.empty())
                return TRUE;
            *reinterpret_cast<string *>(GetWindowLongPtrW(h, DWLP_USER)) = notes;
            EndDialog(h, IDOK);
            return TRUE;
        }
        if (m == WM_COMMAND && LOWORD(k) == IDCANCEL) {
            EndDialog(h, IDCANCEL);
            return TRUE;
        }
        return FALSE;
    }
    void action(int code) {
        if (running) {
            if (code == 307 || code == IDCANCEL) {
                cancel = true;
                text(309, L"Stopping at a safe checkpoint...");
            }
            return;
        }
        cancel = false;
        if (code == IDCANCEL) {
            EndDialog(win, 0);
            return;
        }
        if (code == 306 || code == 307) {
            if (open && (code == 306 || !state.active()))
                archive();
            else
                start(code == 306);
        }
        if (code == 315 && open) {
            lab::Viewer{}.show(win, read(r.dir / "qa-run"));
            return;
        }
        if (code == 310) {
            auto p = open ? r.dir : missions();
            fs::create_directories(p);
            ShellExecuteW(win, L"open", p.c_str(), nullptr, nullptr, SW_SHOW);
        }
        if (code == 311 && open) {
            auto delta = read(r.dir / "changes.diff");
            if (!delta.empty()) {
                auto view =
                    workspace::windowsLines(delta + "\n\nReview / latest feedback\n" + r.feedback());
                text(308, view);
                display = activity;
                text(311, L"Activity");
                if (viewing) {
                    display.clear();
                    showLog();
                    text(311, L"View diff");
                }
                viewing = !viewing;
            }
        }
        if (code == 314 && open && !state.demo && state.step == Step::ready &&
            state.repairs < state.budget) {
            string next;
            if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(320), win, feedbackProc,
                                (LPARAM)&next) != IDOK)
                return;
            r.check(state);
            r.feedback("Director requested changes after playtest. Preserve the original goal.\n" +
                       next);
            state.retry();
            r.save(state);
            restore();
            start(false);
            return;
        }
        if (code == 312 || code == 313) {
            if (code == 313 && !confirm(L"Accept this tested revision as the local base for future "
                                        L"missions? Nothing is pushed."))
                return;
            r.release(state, code == 313);
            if (code == 313)
                restore();
        }
    }
    bool viewing = false;
    RECT rect(int x, int y, int w, int h) {
        RECT a{x, y, x + w, y + h};
        MapDialogRect(win, &a);
        return a;
    }
    void draw(HDC dc) {
        auto stripe = [&](int x, int y, int w, int h, COLORREF c) {
            auto a = rect(x, y, w, h);
            fill(dc, a.left, a.top, a.right - a.left, a.bottom - a.top, c);
        };
        auto title = [&](int x, int y, int w, wstring s, COLORREF c, int size) {
            auto a = rect(x, y, w, size);
            txt(dc, a.left, a.top, s, a.bottom - a.top, c, 600, a.right - a.left);
        };
        stripe(0, 0, 584, 42, panel);
        stripe(0, 0, 4, 42, mint);
        title(15, 10, 220, L"Mission Control", white, 16);
        title(259, 15, 306, L"DAEDALUS   /   0.5.2   +     SWITCHYARD", mint, 9);
        stripe(243, 54, 1, 276, rim);
        int active = stage.load();
        const wchar_t *labels[] = {L"Author", L"Build + test", L"Review", L"Director"};
        for (int i = 0; i < 4; ++i) {
            int x = 258 + i * 79;
            auto color = active > i ? mint : active == i ? amber : muted;
            stripe(x, 56, 74, 2, active < i ? rim : color);
            title(x, 65, 74, L"0" + std::to_wstring(i + 1), color, 9);
            title(x, 79, 74, labels[i], white, 10);
        }
    }
    void drawButton(DRAWITEMSTRUCT &b) {
        bool disabled = b.itemState & ODS_DISABLED;
        bool primary = b.CtlID == 307 || b.CtlID == 313;
        auto &a = b.rcItem;
        fill(b.hDC, 0, 0, a.right, a.bottom,
             disabled                     ? panel
             : b.itemState & ODS_SELECTED ? amber
             : primary                    ? mint
                                          : rim);
        SetBkMode(b.hDC, TRANSPARENT);
        SetTextColor(b.hDC, disabled ? muted : primary ? bg : white);
        wchar_t buf[90];
        GetWindowTextW(b.hwndItem, buf, 90);
        DrawTextW(b.hDC, buf, -1, &a, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (b.itemState & ODS_FOCUS)
            DrawFocusRect(b.hDC, &a);
    }
    static INT_PTR CALLBACK proc(HWND h, UINT msg, WPARAM k, LPARAM l) {
        if (msg == WM_INITDIALOG)
            SetWindowLongPtrW(h, DWLP_USER, l);
        auto self = reinterpret_cast<Board *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!self)
            return FALSE;
        try {
            switch (msg) {
            case WM_INITDIALOG: {
                self->win = h;
                cancel = false;
                self->choices(302,
                              {L"Codex writes / Claude reviews", L"Claude writes / Codex reviews",
                               L"Alternate after acceptance", L"Use accepted track record"},
                              2);
                self->choices(303, {L"0", L"1", L"2", L"3", L"4", L"5"}, 3);
                self->choices(304, {L"Continue, defer review", L"Pause mission"});
                SendDlgItemMessageW(h, 301, EM_SETLIMITTEXT, 2400, 0);
                self->r.publish = [self](string msg) {
                    if (msg.find("drafting") != string::npos ||
                        msg.find("Rehearsal / applying") != string::npos)
                        self->stage = 0;
                    if (msg.find("Configuring") != string::npos)
                        self->stage = 1;
                    if (msg.find("reviewing") != string::npos)
                        self->stage = 2;
                    std::lock_guard g(self->lock);
                    self->activity += msg;
                };
                self->restore();
                SetTimer(h, 1, 200, nullptr);
                return TRUE;
            }
            case WM_CTLCOLORDLG:
                return (INT_PTR)self->base;
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC: {
                bool box = HWND(l) == self->item(301) || HWND(l) == self->item(308);
                SetBkColor(HDC(k), box ? panel : bg);
                SetTextColor(HDC(k), box ? white : HWND(l) == self->item(309) ? mint : muted);
                return (INT_PTR)(box ? self->edit : self->base);
            }
            case WM_DRAWITEM:
                if (k >= 306 && k <= 315) {
                    self->drawButton(*(DRAWITEMSTRUCT *)l);
                    return TRUE;
                }
                break;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                auto dc = BeginPaint(h, &ps);
                self->draw(dc);
                EndPaint(h, &ps);
                return TRUE;
            }
            case WM_TIMER:
                if (self->running) {
                    self->showLog();
                    if (self->ended) {
                        self->worker.join();
                        self->running = false;
                        cancel = false;
                        self->restore();
                        if (!self->issue.empty())
                            self->warn(unicode(self->issue));
                    }
                }
                return TRUE;
            case WM_CLOSE:
                self->action(IDCANCEL);
                return TRUE;
            case WM_COMMAND:
                if (HIWORD(k) == BN_CLICKED) {
                    self->action(LOWORD(k));
                    return TRUE;
                }
                break;
            }
        } catch (const Stop &e) {
            self->warn(e.why);
        } catch (const std::exception &e) {
            self->warn(unicode(e.what()));
        }
        return FALSE;
    }
    void warn(wstring s) { MessageBoxW(win, s.c_str(), L"Mission Control", MB_ICONWARNING); }
    void show(HWND parent) {
        if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(300), parent, proc,
                            (LPARAM)this) == -1)
            throw Stop{L"Cannot open Mission Control."};
    }
};
} // namespace control
