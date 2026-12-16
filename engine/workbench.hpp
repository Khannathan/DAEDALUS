#pragma once
#include "panel.hpp"
namespace view::director {
struct Workbench {
    Panel &panel;
    Editor &editor;
    HWND win{};
    struct Entry {
        string name, op, help, example;
    };
    vector<Entry> tools;
    struct Row {
        int category;
        string id;
    };
    vector<Row> rows;
    Workbench(Panel &p, Editor &e) : panel(p), editor(e) {}
    void fill(int id, const string &s) { SetDlgItemTextW(win, id, workspace::windowsLines(s).c_str()); }
    void add(int id, const string &s) {
        SendDlgItemMessageW(win, id, CB_ADDSTRING, 0, LPARAM(wide(s).c_str()));
    }
    int choice(int id) { return int(SendDlgItemMessageW(win, id, CB_GETCURSEL, 0, 0)); }
    void select(int id, int n) { SendDlgItemMessageW(win, id, CB_SETCURSEL, n, 0); }
    void identify() {
        auto &s = editor.current;
        fill(931, "PRIMARY    /    " + s.selected + "       " + std::to_string(s.roots().size()) +
                      " roots       " + std::to_string(s.nodes.size()) + " entities");
    }
    void example() {
        auto &t = tools.at(choice(932));
        fill(933, t.help);
        fill(934, t.example);
        fill(IDOK, t.op.starts_with("probe.") ? "Measure" : "Apply");
    }
    void init() {
        auto &s = editor.current;
        auto target = s.selected != "-" ? s.selected
                      : s.has("sun")    ? "sun"
                      : s.has("lens")   ? "lens"
                                        : "target";
        auto other = s.secondary.empty() ? (s.has("deck") ? "deck" : "bridge") : s.secondary.front();
        tools = {{"Sightline grid", "probe.grid",
                  "Target ID, start X Y Z, step X Z, columns and rows. 1 means clear.",
                  target + " -8 2 1 0.5 0.25 33 30"},
                 {"Sightline", "probe.sight",
                  "Eye X Y Z, target ID. Measures to the centre of visible bounds.", "0 2 5 " + target},
                 {"Passage clearance", "probe.passage",
                  "Start X Y Z, width axis, half-span, forward step, stations, vertical step, heights.",
                  "0 0.24 -3 x 5 0.1 31 0.16 7"},
                 {"Clear width", "probe.width",
                  "Open point X Y Z, horizontal axis, search limit on each side (m).", "0 0.8 3 x 6"},
                 {"Distance and alignment", "probe.distance",
                  "Two visible IDs. Negative axis gaps indicate overlapping intervals.",
                  target + " " + other},
                 {"Ray cast", "probe.ray", "Start X Y Z and end X Y Z in metres.", "0 8 3 0 -5 3"},
                 {"World bounds", "probe.bounds", "Visible object or assembly ID.", target},
                 {"Scene audit", "probe.audit",
                  "Advisory bounds overlaps and isolated objects. No arguments.", ""},
                 {"Linear array", "selection.linear",
                  "New prefix, number of copies, translation step X Y Z (m).", "line 3 2 0 0"},
                 {"Radial array", "selection.radial",
                  "New prefix, copies, axis, pivot X Y Z, step angle in degrees.", "arc 5 y 0 0 0 60"},
                 {"Mirror layout", "selection.mirror",
                  "New prefix, world axis, plane coordinate. Mesh handedness is retained.",
                  "reflection x 0"},
                 {"Duplicate assemblies", "selection.copy", "New prefix and translation X Y Z (m).",
                  "copy 2 0 0"},
                 {"Align bounds", "selection.align",
                  "Axis and min, center or max. Uses the first selected root.", "y min"},
                 {"Distribute centres", "selection.distribute",
                  "World axis. Select at least three independent roots.", "x"},
                 {"Drop onto surface", "selection.surface",
                  "Independent target ID and gap (m). Start above the target.", other + " 0"}};
        identify();
        for (auto &t : tools)
            add(932, t.name);
        select(932, 0);
        example();
        SendDlgItemMessageW(win, 934, EM_SETLIMITTEXT, 512, 0);
        SendDlgItemMessageW(win, 935, EM_SETLIMITTEXT, 262144, 0);
        fill(935, "Measurements use the current pose. Construction edits the selected roots in one undo "
                  "step.\n\nCheck continuity tests a copy of this scene, including reload, undo, redo "
                  "and a matched render. The editor stays unchanged.");
    }
    void execute() {
        auto &t = tools.at(choice(932));
        auto text = t.op + " " + trim(workspace::field(win, 934));
        check(text.find_first_of("\r\n") == string::npos, "Enter one operation");
        if (t.op.starts_with("probe.")) {
            int rays = 0;
            auto answer = queryLine(Survey(editor.current), text, rays);
            string output;
            for (char c : answer) {
                output += c;
                if (c == ',')
                    output += '\n';
            }
            fill(935, output);
        } else {
            editor.patch(text);
            identify();
            panel.refresh();
            fill(935, "Applied / " + text + "\nSelected / " + editor.current.selected +
                          "\nClose and press Ctrl+Z to undo.");
        }
    }
    void changes() {
        auto &m = panel.m;
        fill(941, m.diff.summary());
        SendDlgItemMessageW(win, 944, LB_RESETCONTENT, 0, 0);
        rows.clear();
        auto collect = [&](int k, const std::set<string> &changes, const Scene &s, string label) {
            if (choice(942) && choice(942) != k)
                return;
            auto ids = choice(943) ? changes : topChanges(s, changes);
            auto index = s.index();
            for (auto &id : ids) {
                auto line = label + "     " + index.at(id)->name + "    /    " + id;
                SendDlgItemMessageW(win, 944, LB_ADDSTRING, 0, LPARAM(wide(line).c_str()));
                rows.push_back({k, id});
            }
        };
        collect(1, m.diff.added, m.candidate, "+");
        collect(2, m.diff.modified, m.candidate, "~");
        collect(3, m.diff.removed, m.base, "-");
        EnableWindow(GetDlgItem(win, IDOK), !rows.empty());
        if (!rows.empty())
            SendDlgItemMessageW(win, 944, LB_SETCURSEL, 0, 0);
    }
    void focus(bool frame) {
        auto k = choice(942);
        int mode = k == 3 ? 1 : k == 1 ? 2 : panel.mode;
        State camera = panel.preview.current.camera;
        if (frame) {
            auto &row = rows.at(SendDlgItemMessageW(win, 944, LB_GETCURSEL, 0, 0));
            mode = row.category == 3 ? 1 : 2;
            auto &s = mode == 1 ? panel.m.base : panel.m.candidate;
            auto b = geometry().boxes(s, s.resolve(), false).at(row.id);
            check(b.valid, "No visible bounds available to frame");
            camera = framed(camera, b, camera.yaw, 20);
        }
        panel.filter = k;
        panel.components = choice(943) == 1;
        panel.highlight = true;
        panel.compare(mode);
        panel.preview.current.camera = camera;
        EndDialog(win, IDOK);
    }
    static INT_PTR CALLBACK handle(HWND h, UINT msg, WPARAM w, LPARAM l) {
        auto a = reinterpret_cast<Workbench *>(GetWindowLongPtrW(h, DWLP_USER));
        try {
            if (msg == WM_INITDIALOG) {
                a = reinterpret_cast<Workbench *>(l);
                SetWindowLongPtrW(h, DWLP_USER, l);
                a->win = h;
                if (a->panel.mode) {
                    for (auto s : {"All changes", "Added", "Modified", "Removed"})
                        a->add(942, s);
                    a->add(943, "Assemblies");
                    a->add(943, "Components");
                    a->select(942, a->panel.filter);
                    a->select(943, a->panel.components);
                    a->changes();
                } else
                    a->init();
                return TRUE;
            }
            if (!a)
                return FALSE;
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(w) == IDCANCEL)) {
                EndDialog(h, 0);
                return TRUE;
            }
            if (msg == WM_COMMAND) {
                int id = LOWORD(w), event = HIWORD(w);
                if (event == CBN_SELCHANGE && (id == 942 || id == 943))
                    a->changes();
                else if (event == CBN_SELCHANGE && id == 932)
                    a->example();
                else if (a->panel.mode &&
                         (id == IDOK || id == 945 || (id == 944 && event == LBN_DBLCLK)))
                    a->focus(id != 945);
                else if (id == IDOK)
                    a->execute();
                else if (id == 936) {
                    auto dir = historyRoot() / ("continuity-" + desk::id());
                    auto result = continuity(a->editor.current, dir);
                    a->fill(935, "PASS    /    Reload, locks, undo, redo and frame match\n" + result);
                } else
                    return FALSE;
                return TRUE;
            }
            if (msg == WM_CTLCOLORDLG || msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORSTATIC ||
                msg == WM_CTLCOLORLISTBOX) {
                auto dc = HDC(w);
                bool label =
                    msg == WM_CTLCOLORDLG || (msg == WM_CTLCOLORSTATIC && GetDlgCtrlID(HWND(l)) != 935);
                auto c = label ? ui::panel : ui::bg;
                SetTextColor(dc, label ? ui::mint : ui::white);
                SetBkColor(dc, c);
                SetDCBrushColor(dc, c);
                return INT_PTR(GetStockObject(DC_BRUSH));
            }
            if (msg == WM_DRAWITEM) {
                auto item = reinterpret_cast<DRAWITEMSTRUCT *>(l);
                auto dc = item->hDC;
                auto r = item->rcItem;
                auto c = item->itemState & ODS_SELECTED                             ? ui::amber
                         : item->CtlID == IDOK && !(item->itemState & ODS_DISABLED) ? ui::mint
                                                                                    : ui::rim;
                SetDCBrushColor(dc, c);
                FillRect(dc, &r, HBRUSH(GetStockObject(DC_BRUSH)));
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, c == ui::rim ? ui::white : ui::bg);
                wchar_t label[64]{};
                GetWindowTextW(item->hwndItem, label, 64);
                DrawTextW(dc, label, -1, &r, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
                if (item->itemState & ODS_FOCUS)
                    DrawFocusRect(dc, &r);
                return TRUE;
            }
        } catch (const std::exception &e) {
            MessageBoxA(h, e.what(), "Meridian", MB_ICONWARNING);
        } catch (const desk::Stop &e) {
            MessageBoxW(h, e.why.c_str(), L"Meridian", MB_ICONWARNING);
        }
        return FALSE;
    }
    void show(HWND owner) {
        panel.before();
        bool restore = panel.h && IsWindowEnabled(panel.h);
        if (restore)
            EnableWindow(panel.h, FALSE);
        auto result =
            DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(panel.mode ? 940 : 930), owner,
                            handle, LPARAM(this));
        if (restore)
            EnableWindow(panel.h, TRUE);
        check(result != -1, "Unable to create spatial tools");
    }
};
} // namespace view::director
