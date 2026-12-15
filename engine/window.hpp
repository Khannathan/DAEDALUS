#pragma once
#include "../studio/windows.hpp"
#include <windowsx.h>
#include <commdlg.h>
#include <shlobj.h>
namespace view {
using std::wstring;
struct Window {
    HWND top{}, canvas{};
    Session s;
    bool open = true, play = true, shot = false, firstMove = false;
    int drag = 0, x = 0, y = 0, preset = 0;
    wstring device = L"Starting Vulkan", stats;
    static constexpr int header = 60, footer = 36;
    int start(int w) const { return w - 7 * 94 - 12; }
    void paint(HWND win) {
        RECT r;
        GetClientRect(win, &r);
        int w = r.right, h = r.bottom;
        if (!w || !h) {
            ValidateRect(win, nullptr);
            return;
        }
        ui::paint(win, w, h, [&](HDC dc) {
            using namespace ui;
            fill(dc, 0, 0, w, header, panel);
            fill(dc, 0, 0, 5, header, mint);
            txt(dc, 19, 14, L"Meridian", 23, white, 650);
            if (start(w) > 248)
                txt(dc, 137, 21, L"VULKAN  /  0.5", 14, mint, 600, 108, true);
            auto &a = s.current;
            wstring labels[] = {L"Camera",
                                a.light == 0   ? L"Sunset"
                                : a.light == 1 ? L"Day"
                                               : L"Blue hour",
                                a.mode == 0   ? L"Lit"
                                : a.mode == 1 ? L"Normals"
                                              : L"Light only",
                                a.grid ? L"Grid on" : L"Grid off",
                                play ? L"Pause" : L"Play",
                                L"Load view",
                                L"Capture"};
            for (int i = 0; i < 7; i++) {
                int left = start(w) + 94 * i;
                fill(dc, left, 13, 87, 34, i == 6 ? mint : rim);
                RECT box{left, 13, left + 87, 47};
                HFONT font = CreateFontW(-15, 0, 0, 0, 550, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                                         CLEARTYPE_QUALITY, 0, L"Segoe UI");
                auto old = SelectObject(dc, font);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, i == 6 ? bg : white);
                DrawTextW(dc, labels[i].c_str(), -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                SelectObject(dc, old);
                DeleteObject(font);
            }
            txt(dc, 16, h - 28, device, 14, mint, 500, std::min(300, w - 590), true);
            txt(dc, w - 576, h - 28, stats, 14, white, 500, 238, true);
            txt(dc, w - 325, h - 28, L"Left drag  Orbit     Right drag  Pan     Wheel  Zoom", 14, muted,
                500, 320);
        });
    }
    void load() {
        wchar_t name[32768] = {};
        auto dir = ui::root() / "examples";
        OPENFILENAMEW of{sizeof(of)};
        of.hwndOwner = top;
        of.lpstrFilter = L"DAEDALUS views\0*.dview\0\0";
        of.lpstrFile = name;
        of.nMaxFile = 32768;
        of.lpstrInitialDir = dir.c_str();
        of.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&of)) {
            Session next;
            next.load(name);
            if (s.current != next.current) {
                Session::push(s.undo, s.current);
                s.redo.clear();
                s.current = next.current;
            }
            play = false;
        }
    }
    void key(int k) {
        auto &a = s.current;
        if (k == VK_ESCAPE)
            open = false;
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
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            if (k == 'Z' && !s.undo.empty()) {
                s.apply("undo");
                play = false;
            }
            if (k == 'Y' && !s.redo.empty()) {
                s.apply("redo");
                play = false;
            }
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
            open = false;
            return 0;
        case WM_GETMINMAXINFO:
            if (!child) {
                reinterpret_cast<MINMAXINFO *>(p)->ptMinTrackSize = {840, 460};
                return 0;
            }
            break;
        case WM_SIZE:
            if (!child && canvas && k != SIZE_MINIMIZED) {
                MoveWindow(canvas, 0, header, LOWORD(p), std::max(1, int(HIWORD(p)) - header - footer),
                           TRUE);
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
            if (!(p & (1LL << 30)))
                key(int(k));
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (child) {
                SetFocus(top);
                SetCapture(canvas);
                drag = msg == WM_LBUTTONDOWN ? 1 : 2;
                firstMove = true;
                x = mx;
                y = my;
            } else if (msg == WM_LBUTTONDOWN && my >= 13 && my < 47) {
                RECT r;
                GetClientRect(top, &r);
                int d = mx - start(r.right);
                int keys[] = {'C', 'L', 'M', 'G', VK_SPACE, VK_F9, VK_F12};
                if (d >= 0 && d < 7 * 94 && d % 94 < 87)
                    key(keys[d / 94]);
            }
            return 0;
        case WM_CAPTURECHANGED:
            drag = 0;
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (drag) {
                drag = 0;
                ReleaseCapture();
            }
            return 0;
        case WM_MOUSEMOVE:
            if (child && drag) {
                float dx = float(mx - x), dy = float(my - y);
                x = mx;
                y = my;
                if (!dx && !dy)
                    return 0;
                float scale = .001f * s.current.radius;
                auto old = s.current;
                s.apply(
                    drag == 1
                        ? "camera.orbit " + std::to_string(-dx * .29f) + " " + std::to_string(dy * .29f)
                        : "camera.pan " + std::to_string(-dx * scale) + " " + std::to_string(dy * scale),
                    firstMove);
                if (old != s.current)
                    firstMove = false;
            }
            return 0;
        case WM_MOUSEWHEEL:
            s.apply("camera.zoom " + std::to_string(std::pow(
                                         .88, std::clamp(GET_WHEEL_DELTA_WPARAM(k) / 120., -15., 15.))));
            return 0;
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
        int w = std::min<int>(1320, desktop.right - desktop.left - 32),
            h = std::min<int>(854, desktop.bottom - desktop.top - 36);
        top =
            CreateWindowW(wc.lpszClassName, L"DAEDALUS Studio 0.5.0    /    Meridian",
                          WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, (desktop.left + desktop.right - w) / 2,
                          (desktop.top + desktop.bottom - h) / 2, w, h, nullptr, nullptr, inst, this);
        check(top, "Cannot create viewport");
        RECT rc;
        GetClientRect(top, &rc);
        canvas = CreateWindowW(wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE, 0, header, rc.right,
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
            int frames = 0;
            while (open) {
                MSG m{};
                while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
                    if (m.message == WM_QUIT)
                        open = false;
                    TranslateMessage(&m);
                    DispatchMessageW(&m);
                }
                if (!open)
                    break;
                if (IsIconic(top)) {
                    WaitMessage();
                    previous = Clock::now();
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
                    s.apply("time.set " +
                                std::to_string(std::fmod(s.current.time + std::min(dt, .1f), 86400.f)),
                            false);
                auto pix = r.render(s.current, shot);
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
                ++frames;
                auto elapsed = std::chrono::duration<double>(now - sample).count();
                if (elapsed > .6) {
                    stats = std::to_wstring(int(frames / elapsed + .5)) + L" FPS   " +
                            std::to_wstring(r.size.width) + L"x" + std::to_wstring(r.size.height) +
                            L"   " + std::to_wstring(r.samples) + L"x MSAA";
                    frames = 0;
                    sample = now;
                    InvalidateRect(top, nullptr, FALSE);
                }
            }
        }
        DestroyWindow(top);
    }
};
} // namespace view
