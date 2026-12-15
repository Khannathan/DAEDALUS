#pragma once
#include "editor.hpp"
#include <chrono>
namespace view {
enum class Gesture { None, Orbit, Pan };

struct DragResult {
    Gesture kind = Gesture::None;
    double seconds = 0;
    uint64_t frames = 0;
    bool refreshHistory = false;
    bool measured() const { return seconds >= 0.75 && frames > 0; }
    double fps() const { return seconds > 0 ? frames / seconds : 0; }
};

// Pointer messages update the camera only. The continuous Vulkan loop consumes
// the latest state, while native controls are refreshed at gesture boundaries.
struct Navigation {
    using Clock = std::chrono::steady_clock;
    Gesture kind = Gesture::None;
    int x = 0, y = 0;
    bool changed = false, historyChanged = false;
    Clock::time_point start{};
    uint64_t firstFrame = 0;
    bool active() const { return kind != Gesture::None; }
    void begin(Gesture gesture, int mx, int my) {
        kind = gesture;
        x = mx;
        y = my;
        changed = false;
        historyChanged = false;
    }
    static bool historyWillChange(const Editor &e) { return e.undo.empty() || !e.redo.empty(); }
    void move(Editor &e, int mx, int my, uint64_t presents, Clock::time_point now) {
        if (!active() || (x == mx && y == my))
            return;
        float dx = float(mx - x), dy = float(my - y);
        x = mx;
        y = my;
        auto cam = e.current.camera;
        if (kind == Gesture::Orbit)
            cam.orbit(float(-dx * .29), float(dy * .29));
        else {
            float scale = .001f * cam.radius;
            cam.pan(-dx * scale, dy * scale);
        }
        if (cam == e.current.camera)
            return;
        if (!changed) {
            historyChanged = historyWillChange(e);
            firstFrame = presents;
            start = now;
        }
        e.changeCamera(cam, !changed);
        changed = true;
    }
    DragResult finish(uint64_t presents, Clock::time_point now) {
        DragResult result;
        if (active() && changed)
            result = {kind, std::chrono::duration<double>(now - start).count(), presents - firstFrame,
                      historyChanged};
        kind = Gesture::None;
        changed = false;
        return result;
    }
    static bool wheel(Editor &e, float detents) {
        auto cam = e.current.camera;
        cam.zoom(std::pow(.88f, std::clamp(detents, -15.f, 15.f)));
        bool refresh = cam != e.current.camera && historyWillChange(e);
        e.changeCamera(cam, true);
        return refresh;
    }
};
} // namespace view
