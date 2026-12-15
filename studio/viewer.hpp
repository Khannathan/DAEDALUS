#pragma once
#include "quality.hpp"
namespace lab {
struct Viewer {
    Imaging imaging;
    HWND h{};
    HBRUSH back = CreateSolidBrush(bg), card = CreateSolidBrush(panel);
    fs::path dir, shot;
    bool overview = false, reference = false, pair = false, pass = false;
    int index = 2;
    Run tested, original;
    std::unique_ptr<Gdiplus::Bitmap> picture;
    ~Viewer() {
        DeleteObject(back);
        DeleteObject(card);
    }
    void change() {
        auto &f = (reference ? original : tested).rows.at(index * 2 + int(overview));
        shot = dir / (reference ? "accepted" : "tested") / (f.id + ".png");
        plain(shot);
        picture.reset(Gdiplus::Bitmap::FromFile(shot.c_str()));
        need(picture && picture->GetLastStatus() == Gdiplus::Ok && picture->GetWidth() == 1280 &&
                 picture->GetHeight() == 720,
             "Missing or damaged QA image.");
        string s = f.id + "    /    " + std::to_string(f.ticks) + " ticks    /    " +
                   std::to_string(f.pixels) + " px " + f.band +
                   (f.warning ? "    /    warning on" : "    /    warning off");
        SetDlgItemTextW(h, 516, unicode(s).c_str());
        RedrawWindow(h, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    }
    void init() {
        for (auto s :
             {L"01    Gate opens", L"02    Before warning", L"03    Final second", L"04    Last tick",
              L"05    Gate closes", L"06    Cross the gate", L"07    Reverse", L"08    Reactivate",
              L"09    Pause", L"10    Reset", L"11    Fault fixture"})
            SendDlgItemMessageW(h, 511, LB_ADDSTRING, 0, (LPARAM)s);
        SendDlgItemMessageW(h, 511, LB_SETCURSEL, index, 0);
        EnableWindow(GetDlgItem(h, 514), pair);
        auto text = read(dir / "report.txt");
        auto task = read(dir / "mission");
        if (valid(task)) {
            auto mdir = local() / "missions" / task;
            if (read(mdir / "qa-run") == dir.filename().string() && fs::exists(mdir / "state")) {
                auto state = mission::State::decode(read(mdir / "state"));
                if (state.tip == read(dir / "revision") &&
                    (state.step == mission::Step::accepted || state.step == mission::Step::ready))
                    text += (state.demo ? "\nScripted review\n" : "\nIndependent review\n") +
                            read(mdir / "feedback.txt");
            }
        }
        SetDlgItemTextW(h, 517, workspace::windowsLines(text).c_str());
        SetDlgItemTextW(h, 520,
                        pair ? L"Switch Accepted / Tested to compare the same frame."
                             : L"Accepted game   /   22 native captures");
        change();
    }
    void button(DRAWITEMSTRUCT &b) {
        auto id = b.CtlID;
        bool focus = id == 521 || id == (overview ? 513 : 512) || id == (reference ? 514 : 515);
        bool off = b.itemState & ODS_DISABLED;
        auto box = b.rcItem;
        auto dc = b.hDC;
        fill(dc, 0, 0, box.right, box.bottom,
             off                          ? panel
             : b.itemState & ODS_SELECTED ? amber
             : focus                      ? mint
                                          : rim);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, off ? muted : focus ? bg : white);
        wchar_t buf[120];
        GetWindowTextW(b.hwndItem, buf, 120);
        DrawTextW(dc, buf, -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (b.itemState & ODS_FOCUS)
            DrawFocusRect(dc, &box);
    }
    void paintReport(HDC dc) {
        auto map = [&](RECT r) {
            MapDialogRect(h, &r);
            return r;
        };
        auto header = map({0, 0, 602, 39}), content = map({163, 47, 587, 249}),
             text = map({15, 8, 199, 24}), details = map({226, 13, 586, 23});
        auto color = pass ? mint : warningRed;
        fill(dc, 0, 0, header.right, header.bottom, panel);
        fill(dc, 0, 0, 6, header.bottom, color);
        txt(dc, text.left, text.top, L"Quality report", text.bottom - text.top, white, 600);
        auto caption = wstring(pass ? L"PASS" : L"FAIL") + L"    /    " +
                       (reference ? L"ACCEPTED"
                        : pair    ? L"CANDIDATE"
                                  : L"ACCEPTED GAME") +
                       L"    /    " + unicode(read(dir / "revision").substr(0, 10));
        txt(dc, details.left, details.top, caption, details.bottom - details.top, color, 600,
            details.right - details.left, true);
        if (!picture)
            return;
        Gdiplus::Graphics g(dc);
        int width = std::min<int>(content.right - content.left, (content.bottom - content.top) * 16 / 9);
        g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
        g.DrawImage(picture.get(), int((content.left + content.right - width) / 2), int(content.top),
                    width, width * 9 / 16);
    }
    static INT_PTR CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_INITDIALOG)
            SetWindowLongPtrW(h, DWLP_USER, l);
        auto a = reinterpret_cast<Viewer *>(GetWindowLongPtrW(h, DWLP_USER));
        if (!a)
            return FALSE;
        try {
            switch (m) {
            case WM_INITDIALOG:
                a->h = h;
                a->init();
                return TRUE;
            case WM_CTLCOLORDLG:
                return (INT_PTR)a->back;
            case WM_CTLCOLORSTATIC:
            case WM_CTLCOLORLISTBOX:
            case WM_CTLCOLOREDIT: {
                bool box = m == WM_CTLCOLORLISTBOX || HWND(l) == GetDlgItem(h, 517);
                SetBkColor(HDC(w), box ? panel : bg);
                SetTextColor(HDC(w), box ? white : muted);
                return (INT_PTR)(box ? a->card : a->back);
            }
            case WM_DRAWITEM:
                a->button(*(DRAWITEMSTRUCT *)l);
                return TRUE;
            case WM_PAINT: {
                PAINTSTRUCT ps;
                auto dc = BeginPaint(h, &ps);
                a->paintReport(dc);
                EndPaint(h, &ps);
                return TRUE;
            }
            case WM_CLOSE:
                EndDialog(h, 0);
                return TRUE;
            case WM_COMMAND: {
                int code = LOWORD(w);
                if (code == 521 || code == IDCANCEL) {
                    EndDialog(h, 0);
                    return TRUE;
                }
                if (code == 511 && HIWORD(w) == LBN_SELCHANGE)
                    a->index = int(SendDlgItemMessageW(h, 511, LB_GETCURSEL, 0, 0));
                else if (code == 512 || code == 513)
                    a->overview = code == 513;
                else if (code == 514 || code == 515)
                    a->reference = a->pair && code == 514;
                else if (code == 518 || code == 519) {
                    auto path = code == 518 ? a->shot : a->dir;
                    need((INT_PTR)ShellExecuteW(h, L"open", path.c_str(), nullptr, nullptr, SW_SHOW) >
                             32,
                         "Cannot open evidence.");
                    return TRUE;
                } else
                    return FALSE;
                a->change();
                return TRUE;
            }
            }
        } catch (...) {
            MessageBoxW(h, L"Cannot load this QA report. Keep the files and run a new check.",
                        L"DAEDALUS", MB_ICONWARNING);
            EndDialog(h, 0);
        }
        return FALSE;
    }
    void show(HWND parent, string id) {
        dir = folder(id);
        pass = read(dir / "verdict") == "PASS";
        tested = Run::decode(read(dir / "tested" / "frames.txt"));
        pair = fs::exists(dir / "accepted" / "frames.txt");
        if (pair)
            original = Run::decode(read(dir / "accepted" / "frames.txt"));
        if (read(dir / "report.txt").find("FAIL   reverse-") != string::npos)
            index = 6;
        need(DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(510), parent, proc,
                             (LPARAM)this) != -1,
             "Cannot open QA viewer.");
    }
};
} // namespace lab
