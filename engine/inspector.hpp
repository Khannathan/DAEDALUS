#pragma once
#include "gizmo.hpp"
#include "../studio/windows.hpp"
#include <commdlg.h>
#include <shlobj.h>
namespace view {
using std::wstring;
inline wstring wide(const string &s) {
    return wstring(s.begin(), s.end());
}
inline wstring scalar(float x, int precision = 9) {
    if (x == 0 && precision < 9)
        return L"0";
    std::wostringstream o;
    o.imbue(std::locale::classic());
    o << std::setprecision(precision) << x;
    return o.str();
}
struct Properties {
    Editor &s;
    Entity e;
    bool add = false;
    vector<string> parents;
    static INT_PTR CALLBACK dialog(HWND h, UINT msg, WPARAM k, LPARAM l) {
        auto self = (Properties *)GetWindowLongPtrW(h, DWLP_USER);
        if (msg == WM_INITDIALOG) {
            self = (Properties *)l;
            SetWindowLongPtrW(h, DWLP_USER, l);
        }
        if (!self)
            return FALSE;
        try {
            if (msg == WM_INITDIALOG) {
                self->init(h);
                return TRUE;
            }
            if (msg == WM_COMMAND && LOWORD(k) == IDOK) {
                self->accept(h);
                EndDialog(h, IDOK);
                return TRUE;
            }
            if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(k) == IDCANCEL)) {
                EndDialog(h, IDCANCEL);
                return TRUE;
            }
        } catch (const std::exception &err) {
            MessageBoxA(h, err.what(), "Check entity properties", MB_ICONWARNING);
            return TRUE;
        }
        return FALSE;
    }
    void init(HWND h) {
        auto set = [&](int n, wstring text) { SetDlgItemTextW(h, n, text.c_str()); };
        auto combo = [&](int n, const vector<string> &choices, const string &selected) {
            for (auto &id : choices) {
                auto label =
                    n == 603 ? (id == "-" ? string("Scene root") : s.current.at(id).name + "  /  " + id)
                             : id;
                auto i = SendDlgItemMessageW(h, n, CB_ADDSTRING, 0, LPARAM(wide(label).c_str()));
                if (id == selected)
                    SendDlgItemMessageW(h, n, CB_SETCURSEL, i, 0);
            }
        };
        if (add)
            SetWindowTextW(h, L"Meridian    /    Add entity");
        parents = {"-"};
        for (auto &id : s.current.order())
            if (!s.current.below(id, e.id))
                parents.push_back(id);
        set(601, wide(e.id));
        set(602, wide(e.name));
        SendDlgItemMessageW(h, 602, EM_SETLIMITTEXT, 48, 0);
        combo(603, parents, e.parent);
        combo(604, shapes(), e.shape);
        combo(620, finishes, e.lamps);
        int n = 610;
        for (auto v : {e.tr.position, e.tr.rotation, e.tr.scale})
            for (float x : {v.x, v.y, v.z})
                set(n++, scalar(x));
        set(621, scalar(e.speed));
        set(623, scalar(e.turn ? e.turn->degreesPerSecond : 0));
        CheckDlgButton(h, 622, e.visible ? BST_CHECKED : BST_UNCHECKED);
    }
    void accept(HWND h) {
        auto text = [&](int n) {
            wchar_t buf[256]{};
            check(GetWindowTextLengthW(GetDlgItem(h, n)) < 255, "Value too long");
            GetDlgItemTextW(h, n, buf, 256);
            wstring w(buf);
            for (auto c : w)
                check(c >= 32 && c <= 126, "Use printable ASCII in names and numbers");
            return string(w.begin(), w.end());
        };
        auto choice = [&](int n, const vector<string> &v) {
            return v.at(size_t(SendDlgItemMessageW(h, n, CB_GETCURSEL, 0, 0)));
        };
        auto name = escaped(text(602)), parent = choice(603, parents), shape = choice(604, shapes());
        string body;
        auto line = [&](string op, string val) {
            body += "entity." + op + " " + e.id + " " + val + "\n";
        };
        if (add)
            line("add", parent + " " + shape + " " + name);
        else {
            line("name", name);
            line("parent", parent);
            line("mesh", shape);
        }
        int i = 610;
        for (auto field : {"position", "rotation", "scale"}) {
            line(field, text(i) + " " + text(i + 1) + " " + text(i + 2));
            i += 3;
        }
        line("lamps", choice(620, finishes));
        line("spin", text(621));
        line("turn", text(623));
        line("visible", IsDlgButtonChecked(h, 622) == BST_CHECKED ? "1" : "0");
        // The inspector is a human edit. File and agent patches separately enforce AI locks.
        auto next = s.current;
        std::istringstream lines(body);
        string command;
        while (std::getline(lines, command))
            sceneCommand(next, command);
        s.commit(std::move(next));
    }
    void show(HWND parent) {
        check(DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(600), parent, dialog,
                              LPARAM(this)) != -1,
              "Cannot open properties");
    }
};
inline fs::path sceneFolder() {
    wchar_t base[MAX_PATH]{};
    check(SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, base)),
          "Cannot find local data");
    auto dir = fs::path(base) / "DAEDALUS" / "Scenes";
    fs::create_directories(dir);
    return dir;
}
inline bool saveAs(HWND top, const Scene &s) {
    wchar_t file[32768] = L"Meridian.dscene";
    auto folder = sceneFolder();
    OPENFILENAMEW of{sizeof(of)};
    of.hwndOwner = top;
    of.lpstrFilter = L"DAEDALUS scene\0*.dscene\0\0";
    of.lpstrFile = file;
    of.nMaxFile = 32768;
    of.lpstrInitialDir = folder.c_str();
    of.lpstrDefExt = L"dscene";
    of.lpstrTitle = L"Save a new scene copy";
    of.Flags = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_NOREADONLYRETURN;
    if (!GetSaveFileNameW(&of))
        return false;
    fs::path out(file);
    check(_wcsicmp(out.extension().c_str(), L".dscene") == 0, "Use a .dscene filename");
    auto data = s.encode();
    check(parseScene(data, Scene{}, false).encode() == data, "Save verification failed");
    auto temp = out;
    temp += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    auto handle =
        CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    check(handle != INVALID_HANDLE_VALUE, "Cannot create temporary file here");
    DWORD done = 0;
    bool ok = WriteFile(handle, data.data(), DWORD(data.size()), &done, nullptr) &&
              done == data.size() && FlushFileBuffers(handle);
    CloseHandle(handle);
    if (!ok || !MoveFileExW(temp.c_str(), out.c_str(), MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        throw std::runtime_error("Could not save. Choose an unused name in a writable folder. Existing "
                                 "scenes are preserved.");
    }
    return true;
}
struct Inspector {
    Editor s;
    Tools tools;
    bool panelOn = true;
    int scroll = 0;
    static constexpr int rail = 314, rowHeight = 24;
    std::set<string> folded = {"signals"};
    string saved = s.current.fingerprint();
    wstring note = L"Shift-click to select several objects";
    mutable uint64_t seenRevision = 0;
    mutable string seenFingerprint;
    bool dirty() const {
        if (seenRevision != s.revision) {
            seenFingerprint = s.current.fingerprint();
            seenRevision = s.revision;
        }
        return saved != seenFingerprint;
    }
    string nextId() const {
        int i = 1;
        while (std::any_of(s.current.nodes.begin(), s.current.nodes.end(), [&](auto &e) {
            auto prefix = "item" + std::to_string(i);
            return e.id == prefix || e.id.starts_with(prefix + ".");
        }))
            i++;
        return "item" + std::to_string(i);
    }
    void reveal() {
        string id = s.current.selected;
        if (id == "-")
            return;
        for (auto p = s.current.at(id).parent; p != "-"; p = s.current.at(p).parent)
            folded.erase(p);
        auto ids = rows();
        for (size_t i = 0; i < ids.size(); i++)
            if (ids[i] == id)
                scroll = std::max(0, int(i) - 2);
    }
    vector<string> rows() const { return s.current.order("-", folded); }
    enum {
        OpenFile = 800,
        SaveFile,
        Undo,
        Redo,
        Add,
        Remove,
        Edit,
        Copy,
        Focus,
        Visibility,
        Expand,
        Select,
        PickTool,
        MoveTool,
        RotateTool,
        ScaleTool,
        SpaceTool,
        SnapTool,
        AlignTool
    };
    struct Hit {
        RECT bounds;
        int code;
        string id;
    };
    vector<Hit> hits;
    void paintSidebar(HDC dc, int w, int h) {
        using namespace ui;
        hits.clear();
        if (!panelOn)
            return;
        auto &scene = s.current;
        int left = w - rail, top = 60, bottom = h - 36, split = bottom - 259;
        auto label = [&](int x, int y, wstring text, int size, COLORREF c, int length,
                         bool mono = false) { txt(dc, left + x, y, text, size, c, 550, length, mono); };
        auto target = [&](int x, int y, int width, int height, int id, string item = "") {
            hits.push_back({{left + x, y, left + x + width, y + height}, id, item});
        };
        auto button = [&](int x, int y, int width, wstring str, int id, bool active = true,
                          bool accent = false) {
            fill(dc, left + x, y, width, 27, !active ? bg : accent ? mint : rim);
            RECT r{left + x, y, left + x + width, y + 27};
            auto f = CreateFontW(-14, 0, 0, 0, 550, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0,
                                 L"Segoe UI");
            auto old = SelectObject(dc, f);
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, !active ? muted : accent ? bg : white);
            DrawTextW(dc, str.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, old);
            DeleteObject(f);
            if (active)
                target(x, y, width, 27, id);
        };
        fill(dc, left, top, rail, bottom - top, panel);
        fill(dc, left, top, 1, bottom - top, rim);
        button(12, top + 6, 61, L"Open", OpenFile);
        button(78, top + 6, 91, L"Save copy", SaveFile, true, true);
        button(174, top + 6, 62, L"Undo", Undo, !s.undo.empty());
        button(241, top + 6, 61, L"Redo", Redo, !s.redo.empty());
        label(14, top + 45,
              L"HIERARCHY  /  " + std::to_wstring(scene.nodes.size()) + (dirty() ? L"  *" : L""), 14,
              mint, 169, true);
        button(188, top + 39, 52, L"+ Add", Add);
        button(245, top + 39, 57, L"Delete", Remove, scene.selected != "-");
        button(12, top + 73, 65, L"Q  Pick", PickTool, true, tools.selectOnly);
        button(82, top + 73, 68, L"W  Move", MoveTool, true,
               !tools.selectOnly && tools.tool == Tool::Move);
        button(155, top + 73, 74, L"E  Rotate", RotateTool, true,
               !tools.selectOnly && tools.tool == Tool::Rotate);
        button(234, top + 73, 68, L"R  Scale", ScaleTool, true,
               !tools.selectOnly && tools.tool == Tool::Scale);
        button(12, top + 105, 65, tools.local ? L"Local" : L"World", SpaceTool);
        button(82, top + 105, 110,
               !tools.snap                  ? L"Snap off"
               : tools.selectOnly           ? L"Snap on"
               : tools.tool == Tool::Move   ? L"Snap  0.5 m"
               : tools.tool == Tool::Rotate ? L"Snap  15°"
                                            : L"Snap  10%",
               SnapTool, true, tools.snap);
        button(197, top + 105, 105, L"Align  0.5 m", AlignTool, scene.selected != "-");
        int listTop = top + 138;
        auto ids = rows();
        int count = std::max(1, (split - listTop) / rowHeight);
        int limit = std::max(0, int(ids.size()) - count);
        scroll = std::clamp(scroll, 0, limit);
        auto world = scene.resolve();
        fill(dc, left + 9, listTop, rail - 18, split - listTop, bg);
        for (int i = scroll; i < std::min(int(ids.size()), scroll + count); i++) {
            auto id = ids[i];
            auto &e = scene.at(id);
            auto &a = world.at(id);
            int y = listTop + (i - scroll) * rowHeight;
            int x = 14 + std::min(a.depth - 1, 6) * 14;
            bool selected = scene.chosen(id);
            if (selected) {
                fill(dc, left + 9, y, rail - 20, rowHeight, RGB(31, 69, 72));
                fill(dc, left + 9, y, 3, rowHeight, scene.selected == id ? mint : RGB(120, 174, 237));
            }
            bool branch = std::any_of(scene.nodes.begin(), scene.nodes.end(),
                                      [&](auto &n) { return n.parent == id; });
            if (branch) {
                label(x, y + 3, folded.contains(id) ? L"+" : L"–", 15, mint, 18);
                target(x - 2, y, 21, rowHeight, Expand, id);
            }
            label(x + 20, y + 2,
                  (scene.protectedIds.contains(id) ? (scene.protectedIds.at(id) ? L"[T] " : L"[L] ")
                                                   : std::wstring{}) +
                      wide(e.name),
                  14, a.visible ? (selected ? mint : white) : muted, 240 - x);
            target(x + 20, y, 243 - x, rowHeight, Select, id);
            label(268, y + 4, e.visible ? (a.visible ? L"ON" : L"---") : L"OFF", 13,
                  a.visible ? mint : muted, 32, true);
            target(264, y, 38, rowHeight, Visibility, id);
        }
        if (limit > 0) {
            int bar = std::max(12, count * rowHeight * count / int(ids.size()));
            fill(dc, w - 7, listTop + (count * rowHeight - bar) * scroll / limit, 3, bar, muted);
        }
        fill(dc, left + 10, split, rail - 20, 1, rim);
        label(14, split + 10, L"INSPECTOR", 14, mint, 105, true);
        if (scene.selected != "-") {
            auto &e = scene.at(scene.selected);
            auto &resolved = world.at(e.id);
            label(125, split + 10,
                  scene.secondary.empty() ? wide(e.shape) + (e.turn ? L"  /  Turn" : L"")
                                          : std::to_wstring(scene.secondary.size() + 1) + L" selected",
                  14, muted, 174, true);
            label(14, split + 29, wide(e.name), 18, white, 284);
            label(14, split + 55, L"ID  " + wide(e.id), 13, muted, 284, true);
            auto triplet = [&](int y, wstring name, V v) {
                label(14, y, name, 13, muted, 71);
                int i = 0;
                for (float value : {v.x, v.y, v.z}) {
                    label(88 + i * 73, y, scalar(value, 5), 13, white, 71, true);
                    i++;
                }
            };
            for (int i = 0; i < 3; i++)
                label(88 + i * 73, split + 76, wstring(1, L"XYZ"[i]), 13,
                      i == 0   ? warningRed
                      : i == 1 ? mint
                               : RGB(124, 180, 255),
                      48, true);
            triplet(split + 94, L"Position", e.tr.position);
            triplet(split + 114, L"Rotation", e.tr.rotation);
            triplet(split + 134, L"Scale", e.tr.scale);
            label(14, split + 158,
                  L"Lamps  " + wide(resolved.lamps) + L"     Spin  " + scalar(resolved.speed, 4) + L"x",
                  14, muted, 284);
            button(12, split + 185, 83, scene.secondary.empty() ? L"Edit" : L"Primary", Edit, true,
                   true);
            button(100, split + 185, 110, L"Duplicate", Copy);
            button(215, split + 185, 86, L"Frame", Focus);
        } else
            label(14, split + 52, L"Select an entity or choose + Add.", 15, muted, 285);
        label(14, split + 225, note, 13, muted, 287);
    }
};
} // namespace view
