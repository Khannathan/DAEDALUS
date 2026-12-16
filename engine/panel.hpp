#pragma once
#include "clients.hpp"
namespace view::director {
struct Panel {
    HWND h{}, owner{};
    Editor *editor{};
    std::function<void()> before, refresh;
    Editor preview;
    int mode = 0;
    bool highlight = false;
    Mission m;
    fs::path initial, matched, proposed;
    string initialCode, pairCodes;
    bool textOnly = false, components = false;
    int filter = 0;
    std::thread worker;
    std::atomic_bool pause{false}, finished{false}, waiting{false};
    std::mutex mutex;
    string pending, activity, draft;
    bool suspended = false;
    bool busy() const { return worker.joinable(); }
    bool ready() const { return !busy() && !suspended && m.stage == Stage::ready; }
    ~Panel() {
        if (busy()) {
            desk::cancel = true;
            worker.join();
        }
        if (h && IsWindow(h))
            DestroyWindow(h);
    }
    void append(string message) {
        std::lock_guard lock(mutex);
        pending += message;
    }
    void run() {
        suspended = false;

        desk::cancel = false;
        pause = false;
        finished = false;
        waiting = false;
        worker = std::thread([this] {
            try {
                m.run();
            } catch (const desk::Stop &e) {
                append(workspace::narrow(e.why) + "\n");
            } catch (const std::exception &e) {
                append(string(e.what()) + "\n");
            } catch (...) {
                append("Mission interrupted\n");
            }
            finished = true;
        });
    }
    void checkpoint() {
        if (pause && !desk::cancel) {
            waiting = true;
            append("Paused at checkpoint\n");
            while (pause && !desk::cancel)
                Sleep(60);
            waiting = false;
        }
        check(!desk::cancel, "Canceled");
    }
    void set(int id, const std::wstring &value) {
        auto item = GetDlgItem(h, id);
        wchar_t old[256]{};
        GetWindowTextW(item, old, 256);
        if (value != old)
            SetWindowTextW(item, value.c_str());
    }
    void enable(int id, bool value) {
        auto item = GetDlgItem(h, id);
        if (bool(IsWindowEnabled(item)) != value)
            EnableWindow(item, value);
    }
    void poll() {
        if (busy() && finished) {
            worker.join();
            if (desk::cancel) {
                desk::cancel = false;
                m.decide(Stage::canceled);
                append("Canceled / scene preserved\n");
            } else if (m.stage != Stage::ready && m.stage != Stage::blocked) {
                suspended = true;
                append("Stopped. Resume retries the incomplete stage.\n");
            }
            refresh();
        }
        string lines;
        {
            std::lock_guard lock(mutex);
            lines.swap(pending);
        }
        if (!lines.empty()) {
            activity += lines;
            if (activity.size() > 24000)
                activity.erase(0, activity.size() - 24000);
            SetDlgItemTextW(h, 914, workspace::windowsLines(activity).c_str());
            SendDlgItemMessageW(h, 914, EM_SETSEL, -1, -1);
            SendDlgItemMessageW(h, 914, WM_VSCROLL, SB_BOTTOM, 0);
        }
        auto &scene = editor->current;
        bool running = busy(), fresh = m.dir.empty(), ok = ready(), canAccept = ok && !m.demo;
        auto id = scene.selected;
        set(901, std::to_wstring(scene.nodes.size()) + L" / 2048     " +
                     std::to_wstring(entityLimit - scene.nodes.size()) + L" free");
        auto prot = scene.protectedIds.find(id);
        set(905, L"AI LOCKS   " + std::to_wstring(scene.protectedIds.size()) + L"     /     " +
                     (id == "-" ? L"Select in editor" : wide(id)) +
                     (prot == scene.protectedIds.end() ? L""
                      : prot->second                   ? L"   [tree]"
                                                       : L"   [object]"));
        for (int i : {902, 903, 904, 909, 910})
            enable(i, fresh);
        for (int i : {906, 907, 908})
            enable(i, fresh && id != "-" && (i != 908 || prot != scene.protectedIds.end()));
        enable(911, (running && !desk::cancel) || suspended);
        set(911, pause || suspended ? L"Resume" : L"Pause");
        enable(912, (running && !desk::cancel) || suspended);
        for (int i : {915, 916, 917})
            enable(i, ok);
        enable(918, mode != 0);
        enable(919, canAccept && m.corrections < m.budget);
        enable(920, canAccept && m.corrections < m.budget);
        enable(921, ok || (!running && m.stage == Stage::blocked));
        enable(922, !running && !fresh && !ok && !suspended && m.stage != Stage::blocked);
        enable(923, !fresh);
        enable(924, canAccept);
        enable(926, !running);
        set(926, textOnly ? L"Text only" : L"Images on");
        set(913, running                      ? (desk::cancel ? L"Canceling"
                                                 : waiting    ? L"Paused"
                                                 : pause      ? L"Pausing after stage"
                                                              : L"Working")
                 : suspended                  ? L"Interrupted"
                 : fresh                      ? L"Ready"
                 : ok                         ? (m.demo ? L"Rehearsal complete" : L"Review passed")
                 : m.stage == Stage::accepted ? L"Accepted"
                 : m.stage == Stage::rejected ? L"Rejected"
                 : m.stage == Stage::blocked  ? L"Blocked"
                                              : L"Canceled");
    }
    void compare(int target) {
        if (target && !ready())
            return;
        before();
        if (target) {
            auto camera = mode ? preview.current.camera : m.base.camera;
            preview = Editor{};
            preview.current = target == 1 ? m.base : m.candidate;
            preview.current.camera = camera;
            preview.current.select("-");
        }
        cacheValid = false;
        mode = target;
        refresh();
        if (h)
            InvalidateRect(h, nullptr, FALSE);
    }
    // Comparison scenes and time are frozen. Only reproject boxes during orbit.
    vector<std::pair<Bounds, int>> marked;
    bool cacheValid = false;
    vector<Vertex> marks(int w, int height) {
        if (!highlight)
            return {};
        auto &s = preview.current;
        Overlay o(s, w, height, {});
        if (!cacheValid) {
            marked.clear();
            auto boxes = geometry().boxes(s, s.resolve(), true);
            auto draw = [&](const std::set<string> &ids, int category, int color) {
                if (filter && filter != category)
                    return;
                auto visible = components ? ids : topChanges(s, ids);
                for (auto &id : visible)
                    if (boxes.at(id).valid)
                        marked.emplace_back(boxes.at(id), color);
            };
            draw(m.diff.modified, 2, 0xffca65);
            if (mode == 1)
                draw(m.diff.removed, 3, 0xff5966);
            else
                draw(m.diff.added, 1, 0x4eedd2);
            cacheValid = true;
        }
        for (auto &[box, color] : marked)
            o.bracket(box, color);
        return std::move(o.vertices);
    }
    void start(bool demo) {
        string goal =
            demo ? "Rehearse two suspended signals with violet rings." : trim(workspace::field(h, 902));
        check(!goal.empty(), "Enter a director objective first.");
        if (!demo) {
            control::checkRoutes();
            for (bool codex : {true, false})
                check(!workspace::client(codex).empty(),
                      mission::provider(codex) + " executable missing from PATH");
        }
        if (!demo) {
            auto warning =
                L"Send your objective, scene data and render evidence through these clients?\n\n" +
                workspace::client(true).wstring() + L"\n" + workspace::client(false).wstring() +
                (textOnly ? std::wstring(L"\n\nText only.")
                          : std::wstring(L"\n\nImages enabled for both clients.")) +
                L" Optional surveys can add up to four client calls per mission. Calls use subscription "
                L"allowances. Check billing and trust settings first.";
            if (MessageBoxW(h, warning.c_str(), L"Start live mission",
                            MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDOK)
                return;
        }
        draft = demo ? workspace::field(h, 902) : "";
        before();
        auto root = historyRoot();
        auto path = root / desk::id();
        desk::plain(path);
        activity.clear();
        m.publish = [this](string text) { append(std::move(text)); };
        m.checkpoint = [this] { checkpoint(); };
        m.render = [this](const Scene &s, const fs::path &d) {
            bool first = m.stage == Stage::inspect;
            auto result = capture(s, d, first ? nullptr : &m.base);
            auto &file = m.stage == Stage::inspect ? initial : proposed;
            file = d / "views.png";
            png(result.pixels, d / "frame.png", false);
            if (first)
                initialCode = png(result.sheet, file);
            else {
                matched = d / "original-matched.png";
                pairCodes = png(result.matched, matched) + " " + png(result.sheet, file);
            }
            return result;
        };
        m.client = [this](bool c, bool a, const string &, const fs::path &path) {
            bool originalOnly = a && m.metrics.empty();
            return invoke(m, c, a, path, originalOnly ? initial : matched,
                          originalOnly ? fs::path{} : proposed, originalOnly ? initialCode : pairCodes,
                          textOnly);
        };
        m.create(editor->current, path, goal, demo, SendDlgItemMessageW(h, 903, CB_GETCURSEL, 0, 0) == 0,
                 int(SendDlgItemMessageW(h, 904, CB_GETCURSEL, 0, 0)));
        if (demo)
            set(902, workspace::unicode(goal));
        run();
    }
    void action(int id) {
        if (id != 915 && id != 916 && id != 917 && id != 918 && !IsWindowEnabled(GetDlgItem(h, id)))
            return;
        if (busy() && id != 911 && id != 912 && id != 923 && id != 925)
            return;
        if (id == 926) {
            textOnly = !textOnly;
        } else if (id >= 906 && id <= 908) {
            before();
            auto next = editor->current;
            check(next.selected != "-" && m.dir.empty(), "Choose an entity before starting");
            if (id == 908)
                next.protectedIds.erase(next.selected);
            else
                next.protectedIds[next.selected] = id == 907;
            editor->commit(std::move(next));
            refresh();
        } else if (id == 909 || id == 910)
            start(id == 909);
        else if (id == 911) {
            if (suspended)
                run();
            else
                pause = !pause;
        } else if (id == 912) {
            if (busy())
                desk::cancel = true;
            else {
                m.decide(Stage::canceled);
                suspended = false;
            }
        } else if (id == 915 || id == 916 || id == 918)
            compare(id == 918 ? 0 : id - 914);
        else if (id == 917) {
            highlight = !highlight;
            if (!mode)
                compare(2);
            refresh();
        } else if (id == 920) {
            auto note = trim(workspace::field(h, 919));
            check(!note.empty(), "Enter your requested change beside Revise.");
            compare(0);
            m.revise(note);
            set(919, L"");
            run();
        } else if (id == 921) {
            compare(0);
            m.decide(Stage::rejected);
            append("Rejected / original retained\n");
        } else if (id == 922) {
            m = Mission{};
            highlight = components = false;
            filter = 0;
            set(902, workspace::unicode(draft));
            set(919, L"");
            set(914, L"");
            activity.clear();
        } else if (id == 923 || id == 925) {
            auto dir = id == 925 ? historyRoot() : m.dir;
            ShellExecuteW(h, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        } else if (id == 924 && ready() && !m.demo) {
            if (MessageBoxW(h, L"Save recovery copies and apply the reviewed changes as one undo step?",
                            L"Accept locally", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
                return;
            compare(0);
            m.accept(*editor);
            append("Accepted / see Files for recovery copies. Ctrl+Z undoes this edit.\n");
            refresh();
        }
        InvalidateRect(h, nullptr, FALSE);
        poll();
    }
    void init() {
        for (auto label : {L"Codex writes / Claude Code reviews", L"Claude Code writes / Codex reviews"})
            SendDlgItemMessageW(h, 903, CB_ADDSTRING, 0, LPARAM(label));
        for (int i = 0; i <= 5; i++)
            SendDlgItemMessageW(h, 904, CB_ADDSTRING, 0, LPARAM(std::to_wstring(i).c_str()));
        SendDlgItemMessageW(h, 903, CB_SETCURSEL, 0, 0);
        SendDlgItemMessageW(h, 904, CB_SETCURSEL, 3, 0);
        SendDlgItemMessageW(h, 902, EM_SETLIMITTEXT, 4000, 0);
        SendDlgItemMessageW(h, 919, EM_SETLIMITTEXT, 1000, 0);
        append("Rehearse adds a scripted pair of signals without AI calls.\nStart live sends your "
               "objective and scene evidence to both clients.\nSelect an object in the editor to "
               "protect it.\n");
        RECT r{}, p{};
        GetWindowRect(owner, &r);
        GetWindowRect(h, &p);
        SetWindowPos(h, nullptr, r.right - (p.right - p.left) - 14, r.top + 56, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER);
        SetTimer(h, 1, 200, nullptr);
        poll();
    }
    static INT_PTR CALLBACK dialog(HWND win, UINT msg, WPARAM k, LPARAM l) {
        auto self = reinterpret_cast<Panel *>(GetWindowLongPtrW(win, DWLP_USER));
        try {
            if (msg == WM_INITDIALOG) {
                self = reinterpret_cast<Panel *>(l);
                SetWindowLongPtrW(win, DWLP_USER, l);
                self->h = win;
                self->init();
                return TRUE;
            }
            if (!self)
                return FALSE;
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(k) == IDCANCEL)) {
                ShowWindow(win, SW_HIDE);
                return TRUE;
            }
            if (msg == WM_TIMER) {
                self->poll();
                return TRUE;
            }
            if (msg == WM_COMMAND && HIWORD(k) == BN_CLICKED && LOWORD(k) >= 906 && LOWORD(k) <= 926) {
                self->action(LOWORD(k));
                return TRUE;
            }
            if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLORSTATIC || msg == WM_CTLCOLOREDIT ||
                msg == WM_CTLCOLORLISTBOX) {
                HDC dc = HDC(k);
                int id = GetDlgCtrlID(HWND(l));
                auto c = msg == WM_CTLCOLORDLG                                             ? ui::panel
                         : msg == WM_CTLCOLORSTATIC && id != 914 && id != 902 && id != 919 ? ui::panel
                                                                                           : ui::bg;
                SetTextColor(dc, c == ui::bg ? ui::white : ui::mint);
                SetBkColor(dc, c);
                SetDCBrushColor(dc, c);
                return INT_PTR(GetStockObject(DC_BRUSH));
            }
            if (msg == WM_DRAWITEM) {
                auto item = reinterpret_cast<DRAWITEMSTRUCT *>(l);
                auto dc = item->hDC;
                auto rect = item->rcItem;
                auto id = item->CtlID;
                bool disabled = item->itemState & ODS_DISABLED;
                bool accent = (id == 926 && !self->textOnly) || id == 910 || id == 924 ||
                              (id == 915 && self->mode == 1) || (id == 916 && self->mode == 2) ||
                              (id == 917 && self->highlight);
                auto bg = disabled                         ? ui::bg
                          : item->itemState & ODS_SELECTED ? ui::amber
                          : accent                         ? ui::mint
                                                           : ui::rim;
                SetDCBrushColor(dc, bg);
                FillRect(dc, &rect, HBRUSH(GetStockObject(DC_BRUSH)));
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, disabled ? RGB(105, 124, 143) : bg == ui::rim ? ui::white : ui::bg);
                wchar_t text[60]{};
                GetWindowTextW(item->hwndItem, text, 60);
                DrawTextW(dc, text, -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                if (item->itemState & ODS_FOCUS)
                    DrawFocusRect(dc, &rect);
                return TRUE;
            }
        } catch (const desk::Stop &e) {
            MessageBoxW(win, e.why.c_str(), L"Scene Director", MB_ICONWARNING);
        } catch (const std::exception &e) {
            MessageBoxA(win, e.what(), "Scene Director", MB_ICONWARNING);
        }
        return FALSE;
    }
    void toggle(HWND top, Editor &s) {
        if (!h) {
            owner = top;
            editor = &s;
            check(CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(900), top, dialog,
                                     LPARAM(this)) != nullptr,
                  "Cannot create Scene Director panel");
        }
        ShowWindow(h, IsWindowVisible(h) ? SW_HIDE : SW_SHOW);
        if (IsWindowVisible(h))
            SetForegroundWindow(h);
    }
};
} // namespace view::director
