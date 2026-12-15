#pragma once
#include "inspector.hpp"
#include "navigation.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <shlobj.h>
namespace view {
using std::wstring;
struct Window : Inspector {
    HWND top{}, canvas{};

    bool open = true, play = true, shot = false;
    int preset = 0;
    Navigation navigation;
    uint64_t presented = 0;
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
            report << (result.kind == Gesture::Orbit ? L"Last orbit   " : L"Last pan   ") << std::fixed
                   << std::setprecision(1) << result.fps() << L" FPS   /   " << result.seconds << L" s";
            lastDrag = report.str();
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
            if (start(w) > 270)
                txt(dc, 137, 21, L"VULKAN / 0.5.1", 14, mint, 600, 130, true);
            auto &a = s.current.camera;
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
            for (int i = 0; i < 8; i++) {
                int left = start(w) + 94 * i;
                fill(dc, left, 13, 87, 34, i == 7 ? mint : i == 0 && panelOn ? RGB(31, 69, 72) : rim);
                RECT box{left, 13, left + 87, 47};
                HFONT font = CreateFontW(-15, 0, 0, 0, 550, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                         CLEARTYPE_QUALITY, 0, L"Segoe UI");
                auto old = SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, i == 7 ? bg : i == 0 && panelOn ? mint : white);
                DrawTextW(dc, labels[i].c_str(), -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, old);
                DeleteObject(font);
            }
            paintSidebar(dc, w, h);
            paintFooter(dc, w, h);
        });
    }
    int canvasWidth(int w) const { return std::max(1, w - (panelOn ? rail : 0)); }
    void layout() {
        RECT r;
        GetClientRect(top, &r);
        MoveWindow(canvas, 0, header, canvasWidth(r.right), std::max(1, int(r.bottom) - header - footer),
                   TRUE);
        InvalidateRect(top, nullptr, FALSE);
    }
    void close() {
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
        if (code == OpenFile)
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
                s.apply("entity.select " + id, false);
                note = L"Selected  /  " + wide(id);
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
                auto pos = sc.at(id).tr.position;
                pos.x += pos.x <= 234 ? (sc.at(id).shape == "group" ? 16 : 2) : -16;
                auto fresh = nextId();
                s.patch("entity.clone " + id + " " + fresh + "\nentity.position " + fresh + " " +
                        vec(pos));
                reveal();
                note = L"Duplicated  /  " + wide(fresh);
            }
            if (code == Remove) {
                auto message = L"Delete " + wide(sc.at(id).name) + L" and all its children? (" +
                               std::to_wstring(sc.order(id).size()) + L" entities)";
                if (MessageBoxW(top, message.c_str(), L"Meridian",
                                MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) {
                    s.apply("entity.remove " + id);
                    note = L"Deleted  /  Undo to restore";
                    reveal();
                }
            }
        }
        InvalidateRect(top, nullptr, FALSE);
    }

    void key(int k) {
        auto &a = s.current.camera;
        if (GetKeyState(VK_CONTROL) & 0x8000) {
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
        if (k == VK_ESCAPE)
            close();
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
        if (k == 'R') {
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
            close();
            return 0;
        case WM_GETMINMAXINFO:
            if (!child) {
                reinterpret_cast<MINMAXINFO *>(p)->ptMinTrackSize = {978, 615};
                return 0;
            }
            break;
        case WM_SIZE:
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
                SetCapture(canvas);
                navigation.begin(msg == WM_LBUTTONDOWN ? Gesture::Orbit : Gesture::Pan, mx, my);
            } else if (msg == WM_LBUTTONDOWN && my >= 13 && my < 47) {
                RECT r;
                GetClientRect(top, &r);
                int d = mx - start(r.right);
                int keys[] = {VK_F4, 'C', 'L', 'M', 'G', VK_SPACE, VK_F9, VK_F12};
                if (d >= 0 && d < 8 * 94 && d % 94 < 87)
                    key(keys[d / 94]);
            } else if (msg == WM_LBUTTONDOWN && panelOn) {
                for (auto hit : hits)
                    if (PtInRect(&hit.bounds, POINT{mx, my})) {
                        act(hit.code, hit.id);
                        break;
                    }
            }
            return 0;
        case WM_CAPTURECHANGED:
        case WM_CANCELMODE:
            finishDrag();
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (navigation.kind == (msg == WM_LBUTTONUP ? Gesture::Orbit : Gesture::Pan)) {
                navigation.move(s, mx, my, presented, Navigation::Clock::now());
                finishDrag();
            }
            return 0;
        case WM_MOUSEMOVE:
            if (child && navigation.active())
                navigation.move(s, mx, my, presented, Navigation::Clock::now());
            return 0;
        case WM_MOUSEWHEEL: {
            POINT pos{mx, my};
            ScreenToClient(top, &pos);
            RECT client;
            GetClientRect(top, &client);
            if (panelOn && pos.x >= client.right - rail) {
                scroll += GET_WHEEL_DELTA_WPARAM(k) > 0 ? -3 : 3;
                InvalidateRect(top, nullptr, FALSE);
                return 0;
            }
            if (Navigation::wheel(s, GET_WHEEL_DELTA_WPARAM(k) / 120.f) && panelOn)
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
            CreateWindowW(wc.lpszClassName, L"DAEDALUS Studio 0.5.1 HF1    /    Meridian",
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
                if (rendered != s.revision ||
                    (s.current.animated() && poseTime != s.current.camera.time)) {
                    poseTime = s.current.camera.time;
                    r.setScene(s.current);
                    rendered = s.revision;
                }
                auto pix = r.render(s.current.camera, shot);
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
        DestroyWindow(top);
    }
};
} // namespace view
