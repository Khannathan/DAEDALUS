#pragma once
#include "inspector.hpp"
#include "navigation.hpp"
#include "workbench.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <shlobj.h>
namespace view {
using std::wstring;
struct Window : Inspector {
    HWND top{}, canvas{};
    director::Panel directorPanel;
    Editor &viewed() { return directorPanel.mode ? directorPanel.preview : s; }
    bool sidebar() const { return panelOn && !directorPanel.mode; }
    Window() {
        directorPanel.before = [this] {
            finishDrag();
            endEdit(false);
            play = false;
            shot = false;
        };
        directorPanel.refresh = [this] {
            ++s.revision;
            if (!directorPanel.mode)
                reveal();
            layout();
        };
    }

    bool open = true, play = true, shot = false;
    int preset = 0;
    Navigation navigation;
    Manipulation drag;
    int downX = 0, downY = 0, dragX = 0, dragY = 0;
    bool pending = false, click = false;
    uint64_t presented = 0, dragFrame = 0;
    Navigation::Clock::time_point dragStart{};
    void preview() {
        if (pending && drag.active()) {
            drag.preview(s, float(dragX), float(dragY));
            pending = false;
        }
    }
    void endEdit(bool accept) {
        if (!drag.active())
            return;
        if (accept)
            preview();
        pending = false;
        bool changed = drag.finish(s, accept);
        if (GetCapture() == canvas)
            ReleaseCapture();
        auto now = Navigation::Clock::now();
        double seconds = std::chrono::duration<double>(now - dragStart).count();
        if (changed && seconds >= .75 && presented > dragFrame) {
            std::wostringstream report;
            report << L"Edit  " << std::fixed << std::setprecision(1)
                   << (presented - dragFrame) / seconds << L" FPS / " << seconds << L" s";
            lastDrag = report.str() + frameStats();
            expires = now + std::chrono::seconds(15);
        }
        note = changed ? L"Transform applied  /  Ctrl+Z to undo" : L"Transform canceled";
        InvalidateRect(top, nullptr, FALSE);
        if (accept && !drag.error.empty())
            MessageBoxA(top, drag.error.c_str(), "Transform canceled", MB_ICONWARNING);
    }
    void pointer(int mx, int my) {
        if (drag.active()) {
            dragX = mx;
            dragY = my;
            pending = true;
            return;
        }
        if (!navigation.active())
            return;
        if (click && std::abs(mx - downX) < 4 && std::abs(my - downY) < 4)
            return;
        click = false;
        navigation.move(viewed(), mx, my, presented, Navigation::Clock::now());
    }
    static bool shift() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }
    void picked(bool scrollToSelection = true) {
        if (scrollToSelection)
            reveal();
        note = s.current.selected == "-" ? L"Selection cleared"
                                         : L"Selected  /  " + wide(s.current.selected);
        InvalidateRect(top, nullptr, FALSE);
    }
    vector<double> frameTimes;
    Navigation::Clock::time_point lastFrame{};
    wstring frameStats() {
        if (frameTimes.empty())
            return L"";
        std::wostringstream out;
        out << std::fixed << std::setprecision(1) << L"   med " << director::percentile(frameTimes, .5)
            << L"   p95 " << director::percentile(frameTimes, .95) << L" ms";
        return out.str();
    }
    wstring lastDrag;
    Navigation::Clock::time_point expires{};
    wstring device = L"Starting Vulkan", stats;
    static constexpr int header = 60, footer = 36;
    int start(int w) const { return w - 8 * 94 - 12; }
    void refreshFooter() {
        RECT r;
        GetClientRect(top, &r);
        r.top = std::max<LONG>(0, r.bottom - footer);
        InvalidateRect(top, &r, FALSE);
    }
    void paintFooter(HDC dc, int w, int h) {
        using namespace ui;
        txt(dc, 16, h - 28, device, 14, mint, 500, std::min(300, w - 590), true);
        txt(dc, w - 576, h - 28, stats, 14, white, 500, 238, true);
        if (drag.active()) {
            auto str = tools.tool == Tool::Move     ? scalar(drag.value, 4) + L" m"
                       : tools.tool == Tool::Rotate ? scalar(drag.value, 4) + L" degrees"
                                                    : scalar(1 + drag.value, 4) + L"x";
            txt(dc, w - 325, h - 28,
                drag.error.empty() ? str + L"    /    Esc cancels" : L"Outside limits  /  Esc cancels",
                14, mint, 500, 320);
            return;
        }
        bool show = Navigation::Clock::now() < expires;
        txt(dc, w - 325, h - 28,
            show ? lastDrag : L"Left drag  Orbit     Right drag  Pan     Wheel  Zoom", 14,
            show ? mint : muted, 500, 320);
    }
    void finishDrag() {
        if (!navigation.active())
            return;
        auto now = Navigation::Clock::now();
        auto result = navigation.finish(presented, now);
        if (result.measured()) {
            std::wostringstream report;
            report << (result.kind == Gesture::Orbit ? L"Orbit  " : L"Pan  ") << std::fixed
                   << std::setprecision(1) << result.fps() << L" FPS / " << result.seconds << L" s";
            lastDrag = report.str() + frameStats();
            expires = now + std::chrono::seconds(15);
            refreshFooter();
        }
        if (result.refreshHistory && panelOn)
            InvalidateRect(top, nullptr, FALSE);
        if (GetCapture() == canvas)
            ReleaseCapture();
    }
    void paint(HWND win) {
        RECT r;
        GetClientRect(win, &r);
        int w = r.right, h = r.bottom;
        if (!w || !h) {
            ValidateRect(win, nullptr);
            return;
        }
        // Polling the frame counter must not serialize the scene, rebuild the
        // inspector or allocate a window-sized bitmap.
        RECT update{};
        if (GetUpdateRect(win, &update, FALSE) && update.top >= h - footer) {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(win, &ps);
            ui::fill(dc, 0, h - footer, w, footer, ui::bg);
            paintFooter(dc, w, h);
            EndPaint(win, &ps);
            return;
        }
        ui::paint(win, w, h, [&](HDC dc) {
            using namespace ui;
            fill(dc, 0, 0, w, header, panel);
            fill(dc, 0, 0, 5, header, mint);
            txt(dc, 19, 14, L"Meridian", 23, white, 650);
            bool comparing = directorPanel.mode != 0;
            if (comparing) {
                txt(dc, 139, 20, directorPanel.mode == 1 ? L"ORIGINAL" : L"PROPOSED", 15, mint, 600, 98,
                    true);
                if (start(w) > 625)
                    txt(dc, 240, 20, L"Mint +    Amber edit    Red removal", 14, white, 500, 286);
            } else if (start(w) > 460)
                txt(dc, 137, 21, L"VULKAN / 0.5.4", 14, mint, 600, 130, true);
            auto &a = viewed().current.camera;
            wstring labels[] = {panelOn ? L"Scene  <" : L"Scene  >",
                                L"Camera",
                                a.light == 0   ? L"Sunset"
                                : a.light == 1 ? L"Day"
                                               : L"Blue hour",
                                a.mode == 0   ? L"Lit"
                                : a.mode == 1 ? L"Normals"
                                              : L"Light only",
                                a.grid ? L"Grid on" : L"Grid off",
                                play ? L"Pause" : L"Play",
                                L"Load file",
                                L"Capture"};
            if (comparing) {
                labels[0] = L"Original";
                labels[1] = L"Proposed";
                labels[2] = L"Highlights";
                labels[3] = L"Editor";
                labels[4] = L"Grid";
                labels[5] = L"Camera";
                labels[6] = L"Light";
                labels[7] = L"Director";
            }
            int first = comparing ? (start(w) > 335 ? -1 : 0) : (start(w) > 325 ? -2 : -1);
            for (int i = first; i < 8; i++) {
                bool primary = i == 7 || (i == -1 && !comparing);
                bool on = comparing
                              ? (i == directorPanel.mode - 1 || (i == 2 && directorPanel.highlight))
                              : (i == 0 && panelOn);
                int left = start(w) + 94 * i;
                fill(dc, left, 13, 87, 34, primary ? mint : on ? RGB(31, 69, 72) : rim);
                RECT box{left, 13, left + 87, 47};
                HFONT font = CreateFontW(-15, 0, 0, 0, 550, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                         CLEARTYPE_QUALITY, 0, L"Segoe UI");
                auto old = SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, primary ? bg : on ? mint : white);
                DrawTextW(dc,
                          i == -2   ? L"Spatial"
                          : i == -1 ? (comparing ? L"Changes" : L"Director")
                                    : labels[i].c_str(),
                          -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, old);
                DeleteObject(font);
            }
            if (!comparing)
                paintSidebar(dc, w, h);
            paintFooter(dc, w, h);
        });
    }
    int canvasWidth(int w) const { return std::max(1, w - (sidebar() ? rail : 0)); }
    void layout() {
        RECT r;
        GetClientRect(top, &r);
        MoveWindow(canvas, 0, header, canvasWidth(r.right), std::max(1, int(r.bottom) - header - footer),
                   TRUE);
        InvalidateRect(top, nullptr, FALSE);
    }
    void close() {
        if (directorPanel.busy() || directorPanel.ready() || directorPanel.suspended) {
            if (MessageBoxW(top,
                            L"Close this mission and leave its evidence on disk? A pending proposal "
                            L"cannot be approved after exit.",
                            L"Scene Director", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
                return;
        }
        if (!dirty() ||
            MessageBoxW(top,
                        L"Leave without saving the scene edits? Choose No to return and use Save copy.",
                        L"Unsaved scene", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES)
            open = false;
    }
    void load() {
        wchar_t name[32768] = {};
        auto dir = ui::root() / "examples";
        OPENFILENAMEW of{sizeof(of)};
        of.hwndOwner = top;
        of.lpstrFilter =
            L"DAEDALUS scenes, patches and "
            L"views\0*.dscene;*.dpatch;*.dview\0Scenes\0*.dscene\0Patches\0*.dpatch\0Views\0*.dview\0\0";
        of.lpstrFile = name;
        of.nMaxFile = 32768;
        of.lpstrInitialDir = dir.c_str();
        of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (!GetOpenFileNameW(&of))
            return;
        auto data = readScene(name);
        if (data.starts_with("DSCENE ") && dirty() &&
            MessageBoxW(top,
                        L"Open another scene with unsaved changes? Undo can bring back this scene while "
                        L"the window stays open.",
                        L"Meridian", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) != IDYES)
            return;
        s.read(data);
        if (data.starts_with("DSCENE ")) {
            saved = s.current.fingerprint();
            folded = {"signals"};
            scroll = 0;
            reveal();
            note = L"Scene loaded  /  " + std::to_wstring(s.current.nodes.size()) + L" entities";
        } else if (data.starts_with("DPATCH ")) {
            reveal();
            note = L"Patch applied  /  Undo to revert";
        } else
            note = L"View loaded  /  Scene preserved";
        play = false;
    }
    void act(int code, string id = {}) {
        auto &sc = s.current;
        if (id.empty())
            id = sc.selected;
        if (code >= PickTool && code <= ScaleTool) {
            tools.selectOnly = code == PickTool;
            if (!tools.selectOnly)
                tools.tool = Tool(code - MoveTool);
            note = tools.selectOnly ? L"Click to pick  /  Shift adds or removes"
                                    : L"Drag a handle  /  Esc cancels";
        } else if (code == SpaceTool)
            tools.local = !tools.local;
        else if (code == SnapTool)
            tools.snap = !tools.snap;
        else if (code == AlignTool) {
            play = false;
            s.apply("selection.grid 0.5");
            note = L"Selection pivot aligned to world grid";
        } else if (code == OpenFile)
            load();
        else if (code == SaveFile) {
            play = false;
            if (saveAs(top, sc)) {
                saved = sc.fingerprint();
                note = L"New scene copy saved";
            }
        } else if (code == Undo || code == Redo) {
            if (!(code == Undo ? s.undo : s.redo).empty()) {
                s.apply(code == Undo ? "undo" : "redo");
                play = false;
                note = code == Undo ? L"Change undone" : L"Change restored";
                reveal();
            }
        } else if (code == Add) {
            Entity e{nextId(), id, "cube", "New cube", {{0, 1, 0}}};
            play = false;
            Properties{s, e, true}.show(top);
            if (s.current.selected == e.id) {
                reveal();
                note = L"Entity added";
            }
        } else if (id != "-" && sc.has(id)) {
            if (code == Select) {
                s.apply((shift() ? "selection.toggle " : "entity.select ") + id, false);
                picked(false);
            }
            if (code == Expand) {
                if (!folded.erase(id))
                    folded.insert(id);
            }
            if (code == Visibility) {
                s.apply("entity.visible " + id + (sc.at(id).visible ? " 0" : " 1"));
                note = L"Visibility changed  /  " + wide(id);
            }
            if (code == Edit) {
                play = false;
                auto before = s.revision;
                Properties{s, sc.at(id)}.show(top);
                if (before != s.revision) {
                    note = L"Properties applied  /  " + wide(id);
                    reveal();
                }
            }
            if (code == Focus) {
                s.apply("entity.frame " + id);
                note = L"Camera centered on pivot";
            }
            if (code == Copy) {
                play = false;
                auto fresh = nextId();
                s.apply("selection.copy " + fresh + " 2 0 0");
                reveal();
                note = L"Duplicated  /  Moved copies 2 m along X";
            }
            if (code == Remove) {
                size_t count = 0;
                for (auto &root : sc.roots())
                    count += sc.order(root).size();
                auto message =
                    L"Delete the selection and its children? (" + std::to_wstring(count) + L" entities)";
                if (MessageBoxW(top, message.c_str(), L"Meridian",
                                MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) {
                    s.apply("selection.remove");
                    note = L"Deleted  /  Undo to restore";
                }
            }
        }
        InvalidateRect(top, nullptr, FALSE);
    }

    void key(int k) {
        if (k == VK_F7) {
            director::Workbench(directorPanel, s).show(top);
            return;
        }
        if (k == VK_F8) {
            directorPanel.toggle(top, s);
            return;
        }
        if (k == VK_F6 && directorPanel.ready()) {
            directorPanel.compare(directorPanel.mode == 2 ? 1 : 2);
            return;
        }
        if (directorPanel.mode) {
            auto &e = viewed();
            if (k == VK_ESCAPE)
                directorPanel.compare(0);
            if (k == 'C')
                e.apply("camera.preset " + std::to_string(preset = (preset + 1) % 4), false);
            if (k == 'L')
                e.apply("light.set " + std::to_string((e.current.camera.light + 1) % 3), false);
            if (k == 'G')
                e.apply("grid.set " + std::to_string(!e.current.camera.grid), false);
            return;
        }
        auto &a = s.current.camera;
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (k == 'N') {
                if (!dirty() ||
                    MessageBoxW(top, L"Start an empty scene? Save a copy first to keep unsaved work.",
                                L"New scene", MB_OKCANCEL | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDOK) {
                    s.read("DSCENE 1\nscene.empty\ncamera.set 26 20 13 44\ncamera.target 0 1 "
                           "0\ngrid.set 1\nlight.set 1\nscene.end\n");
                    saved = s.current.fingerprint();
                    panelOn = true;
                    play = false;
                    tools = {};
                    scroll = 0;
                    folded.clear();
                    note = L"Empty scene  /  Choose + Add";
                    layout();
                }
            }
            if (k == 'S')
                act(SaveFile);
            if (k == 'O')
                act(OpenFile);
            if (k == 'Z')
                act(Undo);
            if (k == 'Y')
                act(Redo);
            if (k == 'D')
                act(Copy);
            return;
        }
        if (k == VK_ESCAPE || k == 'Q')
            act(PickTool);
        if (k == 'W')
            act(MoveTool);
        if (k == 'E')
            act(RotateTool);
        if (k == 'R')
            act(ScaleTool);
        if (k == 'X')
            act(SpaceTool);
        if (k == 'S')
            act(SnapTool);
        if (k == VK_DELETE)
            act(Remove);
        if (k == VK_RETURN)
            act(Edit);
        if (k == 'F')
            act(Focus);
        if (k == 'H')
            act(Visibility);
        if (k == VK_F4) {
            panelOn = !panelOn;
            layout();
        }
        if (k == VK_SPACE)
            play = !play;
        if (k == VK_F9)
            load();
        if (k == VK_F12)
            shot = true;
        if (k == 'C')
            k = '1' + (preset + 1) % 4;
        if (k >= '1' && k <= '4') {
            preset = k - '1';
            s.apply("camera.preset " + std::to_string(preset));
        }
        if (k == 'L')
            s.apply("light.set " + std::to_string((a.light + 1) % 3));
        if (k == 'M')
            s.apply("mode.set " + std::to_string((a.mode + 1) % 3));
        if (k == 'G')
            s.apply("grid.set " + std::to_string(!a.grid));
        if (k == VK_HOME) {
            s.apply("reset");
            preset = 0;
        }
        InvalidateRect(top, nullptr, FALSE);
    }
    void saveShot(Renderer &r, const Pixels &pix) {
        wchar_t base[MAX_PATH]{};
        check(
            SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, base)),
            "Cannot find local data");
        auto dir = fs::path(base) / "DAEDALUS" / "Captures" /
                   ("Meridian-" + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(
                                                     std::chrono::system_clock::now().time_since_epoch())
                                                     .count()));
        check(fs::create_directories(dir), "Cannot create capture folder");
        save(dir, s.current, r, pix);
        ShellExecuteW(top, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    static LRESULT CALLBACK handle(HWND win, UINT msg, WPARAM k, LPARAM p) {
        if (msg == WM_NCCREATE)
            SetWindowLongPtrW(win, GWLP_USERDATA,
                              LONG_PTR(reinterpret_cast<CREATESTRUCTW *>(p)->lpCreateParams));
        auto self = reinterpret_cast<Window *>(GetWindowLongPtrW(win, GWLP_USERDATA));
        if (self)
            try {
                return self->event(win, msg, k, p);
            } catch (const std::exception &e) {
                MessageBoxA(win, e.what(), "Meridian", MB_ICONWARNING);
                return 0;
            }
        return DefWindowProcW(win, msg, k, p);
    }
    LRESULT event(HWND win, UINT msg, WPARAM k, LPARAM p) {
        int mx = GET_X_LPARAM(p), my = GET_Y_LPARAM(p);
        bool child = bool(GetWindowLongPtrW(win, GWL_STYLE) & WS_CHILD);
        switch (msg) {
        case WM_CLOSE:
            endEdit(false);
            close();
            return 0;
        case WM_GETMINMAXINFO:
            if (!child) {
                reinterpret_cast<MINMAXINFO *>(p)->ptMinTrackSize = {1020, 650};
                return 0;
            }
            break;
        case WM_SIZE:
            if (!child && canvas)
                endEdit(false);
            if (!child && canvas && k != SIZE_MINIMIZED) {
                MoveWindow(canvas, 0, header, canvasWidth(LOWORD(p)),
                           std::max(1, int(HIWORD(p)) - header - footer), TRUE);
                InvalidateRect(win, nullptr, FALSE);
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            if (child)
                ValidateRect(win, nullptr);
            else
                paint(win);
            return 0;
        case WM_KEYDOWN:
            if (!(p & (1LL << 30))) {
                if (drag.active()) {
                    if (k == VK_ESCAPE)
                        endEdit(false);
                    return 0;
                }
                if (k != VK_SHIFT && k != VK_CONTROL && k != VK_MENU)
                    finishDrag();
                key(int(k));
            }
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (child) {
                finishDrag();
                SetFocus(top);
                if (drag.active()) {
                    endEdit(false);
                    return 0;
                }
                frameTimes.clear();
                lastFrame = {};
                downX = mx;
                downY = my;
                click = msg == WM_LBUTTONDOWN && sidebar();
                if (click && !tools.selectOnly && !shift()) {
                    RECT r;
                    GetClientRect(canvas, &r);
                    auto grip = Overlay(s.current, r.right, r.bottom, tools).hit(float(mx), float(my));
                    if (grip.index >= 0) {
                        play = false;
                        click = false;
                        drag.begin(s.current, grip, tools, float(mx), float(my));
                        dragFrame = presented;
                        dragStart = Navigation::Clock::now();
                        SetCapture(canvas);
                        InvalidateRect(top, nullptr, FALSE);
                        return 0;
                    }
                }
                SetCapture(canvas);
                navigation.begin(msg == WM_LBUTTONDOWN ? Gesture::Orbit : Gesture::Pan, mx, my);
            } else if (msg == WM_LBUTTONDOWN && my >= 13 && my < 47) {
                RECT r;
                GetClientRect(top, &r);
                int d = mx - start(r.right);
                int keys[] = {VK_F4, 'C', 'L', 'M', 'G', VK_SPACE, VK_F9, VK_F12};
                if ((directorPanel.mode && start(r.right) > 335 && d >= -94 && d < -7) ||
                    (!directorPanel.mode && start(r.right) > 325 && d >= -188 && d < -101))
                    key(VK_F7);
                else if (!directorPanel.mode && d >= -94 && d < -7)
                    key(VK_F8);
                if (d >= 0 && d < 8 * 94 && d % 94 < 87) {
                    int i = d / 94;
                    if (!directorPanel.mode)
                        key(keys[i]);
                    else if (i < 4)
                        directorPanel.action(915 + i);
                    else
                        key(i == 4 ? 'G' : i == 5 ? 'C' : i == 6 ? 'L' : VK_F8);
                }
            } else if (msg == WM_LBUTTONDOWN && sidebar()) {
                for (auto hit : hits)
                    if (PtInRect(&hit.bounds, POINT{mx, my})) {
                        act(hit.code, hit.id);
                        break;
                    }
            }
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            endEdit(false);
            finishDrag();
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (drag.active() && msg == WM_LBUTTONUP) {
                pointer(mx, my);
                endEdit(true);
                return 0;
            }
            if (navigation.kind == (msg == WM_LBUTTONUP ? Gesture::Orbit : Gesture::Pan)) {
                pointer(mx, my);
                bool select = click;
                finishDrag();
                if (select) {
                    RECT r;
                    GetClientRect(canvas, &r);
                    if (PtInRect(&r, POINT{mx, my})) {
                        s.apply("selection.pick " + std::to_string(r.right) + " " +
                                    std::to_string(r.bottom) + " " + std::to_string(mx) + " " +
                                    std::to_string(my) + (shift() ? " toggle" : " replace"),
                                false);
                        picked();
                    }
                }
            }
            return 0;
        case WM_MOUSEMOVE:
            if (child)
                pointer(mx, my);
            return 0;
        case WM_MOUSEWHEEL: {
            if (drag.active() || navigation.active())
                return 0;
            POINT pos{mx, my};
            ScreenToClient(top, &pos);
            RECT client;
            GetClientRect(top, &client);
            if (sidebar() && pos.x >= client.right - rail) {
                scroll += GET_WHEEL_DELTA_WPARAM(k) > 0 ? -3 : 3;
                InvalidateRect(top, nullptr, FALSE);
                return 0;
            }
            if (Navigation::wheel(viewed(), GET_WHEEL_DELTA_WPARAM(k) / 120.f) && panelOn)
                InvalidateRect(top, nullptr, FALSE);
            return 0;
        }
        }
        return DefWindowProcW(win, msg, k, p);
    }
    void run(HINSTANCE inst) {
        WNDCLASSW wc{};
        wc.lpfnWndProc = handle;
        wc.hInstance = inst;
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = L"DaedalusMeridian";
        check(RegisterClassW(&wc), "Cannot register viewport");
        RECT desktop{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &desktop, 0);
        int w = std::min<int>(1520, desktop.right - desktop.left - 32),
            h = std::min<int>(854, desktop.bottom - desktop.top - 36);
        top =
            CreateWindowW(wc.lpszClassName, L"DAEDALUS Studio 0.5.4    /    Meridian",
                          WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, (desktop.left + desktop.right - w) / 2,
                          (desktop.top + desktop.bottom - h) / 2, w, h, nullptr, nullptr, inst, this);
        check(top, "Cannot create viewport");
        RECT rc;
        GetClientRect(top, &rc);
        canvas =
            CreateWindowW(wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, header, canvasWidth(rc.right),
                          rc.bottom - header - footer, top, nullptr, inst, this);
        check(canvas, "Cannot create Vulkan canvas");
        ShowWindow(top, SW_SHOW);
        UpdateWindow(top);
        {
            Mesh mesh;
            Renderer r;
            r.open(mesh, canvas);
            wchar_t gpu[512]{};
            MultiByteToWideChar(CP_UTF8, 0, r.props.deviceName, -1, gpu, 512);
            device = gpu;
            using Clock = std::chrono::steady_clock;
            auto previous = Clock::now(), sample = previous;
            uint64_t sampleFrame = 0;
            uint64_t rendered = s.revision;
            float poseTime = 0;
            while (open) {
                MSG m{};
                // Give rendering a turn even with a continuous stream of input.
                for (int budget = 64; budget > 0 && open && PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE);
                     --budget) {
                    if (m.message == WM_QUIT)
                        open = false;
                    if (directorPanel.h &&
                        (m.hwnd == directorPanel.h || IsChild(directorPanel.h, m.hwnd))) {
                        if (m.message == WM_KEYDOWN && (m.wParam == VK_F8 || m.wParam == VK_F7 ||
                                                        m.wParam == VK_F6 || m.wParam == VK_ESCAPE)) {
                            if (m.wParam == VK_ESCAPE && !directorPanel.mode)
                                ShowWindow(directorPanel.h, SW_HIDE);
                            else
                                key(int(m.wParam));
                            continue;
                        }
                        if (IsDialogMessageW(directorPanel.h, &m))
                            continue;
                    }
                    TranslateMessage(&m);
                    DispatchMessageW(&m);
                }
                if (!open)
                    break;
                if (IsIconic(top)) {
                    WaitMessage();
                    previous = sample = Clock::now();
                    sampleFrame = presented;
                    continue;
                }
                GetClientRect(canvas, &rc);
                if (rc.right <= 0 || rc.bottom <= 0) {
                    Sleep(25);
                    continue;
                }
                if (r.stale || r.size.width != uint32_t(rc.right) ||
                    r.size.height != uint32_t(rc.bottom))
                    r.resize(rc.right, rc.bottom);
                if (!r.swap) {
                    Sleep(25);
                    continue;
                }
                auto now = Clock::now();
                float dt = std::chrono::duration<float>(now - previous).count();
                previous = now;
                if (play && !shot)
                    s.apply("time.set " + std::to_string(std::fmod(
                                              s.current.camera.time + std::min(dt, .1f), 86400.f)),
                            false);
                preview();
                auto &shown = viewed().current;
                if (rendered != s.revision || (shown.animated() && poseTime != shown.camera.time)) {
                    poseTime = shown.camera.time;
                    r.setScene(shown);
                    rendered = s.revision;
                }
                vector<Vertex> handles;
                if (directorPanel.mode)
                    handles = directorPanel.marks(rc.right, rc.bottom);
                else if (panelOn && !shot && !navigation.active())
                    handles = Overlay(shown, rc.right, rc.bottom, tools, drag.grip.index).vertices;
                auto pix = r.render(shown.camera, shot, handles);
                if (r.presented != presented && (navigation.changed || drag.active())) {
                    auto clock = Navigation::Clock::now();
                    if (lastFrame != Navigation::Clock::time_point{} && frameTimes.size() < 65536)
                        frameTimes.push_back(
                            std::chrono::duration<double, std::milli>(clock - lastFrame).count());
                    lastFrame = clock;
                }
                presented = r.presented;
                if (shot && !pix.empty()) {
                    shot = false;
                    play = false;
                    InvalidateRect(top, nullptr, FALSE);
                    try {
                        saveShot(r, pix);
                    } catch (const std::exception &e) {
                        MessageBoxA(top, e.what(), "Capture", MB_ICONWARNING);
                    }
                }
                auto completed = Clock::now();
                auto elapsed = std::chrono::duration<double>(completed - sample).count();
                if (elapsed > .6) {
                    stats = std::to_wstring(int((presented - sampleFrame) / elapsed + .5)) + L" FPS   " +
                            std::to_wstring(r.size.width) + L"x" + std::to_wstring(r.size.height) +
                            L"   " + std::to_wstring(r.samples) + L"x MSAA";
                    sampleFrame = presented;
                    sample = completed;
                    refreshFooter();
                }
            }
        }
        if (directorPanel.busy()) {
            desk::cancel = true;
            directorPanel.worker.join();
        }
        if (!directorPanel.m.dir.empty()) {
            auto &m = directorPanel.m;
            if (!fs::exists(m.dir / "decision.txt"))
                m.decide(director::Stage::canceled);
        }
        DestroyWindow(top);
    }
};
} // namespace view
