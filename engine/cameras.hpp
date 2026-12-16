#pragma once
#include "director.hpp"
namespace view::director {
inline State framed(State camera, const Bounds &box, float yaw, float pitch) {
    auto p = middle(box);
    camera.target = {std::clamp(p.x, -30.f, 30.f), std::clamp(p.y, -5.f, 25.f),
                     std::clamp(p.z, -30.f, 30.f)};
    camera.yaw = turn(yaw);
    camera.pitch = pitch;
    camera.fov = 44;
    float radius = .5f * length(box.hi - box.lo) + length(camera.target - p);
    camera.radius = std::clamp(radius * 1.08f / std::sin(rad * 22), 3.f, 75.f);
    return camera;
}
inline std::set<string> topChanges(const Scene &s, const std::set<string> &ids) {
    auto lookup = s.index();
    std::set<string> roots;
    for (auto &id : ids) {
        auto p = lookup.at(id)->parent;
        while (p != "-" && !ids.contains(p))
            p = lookup.at(p)->parent;
        if (p == "-")
            roots.insert(id);
    }
    return roots;
}
struct Views {
    vector<State> poses;
    vector<string> titles;
    void add(State a, string title) {
        poses.push_back(a);
        titles.push_back(title);
    }
    Views(const Scene &s, const Scene *source) {
        auto camera = s.camera;
        add(camera, "saved");
        auto survey = Survey(s);
        Bounds all;
        for (auto &item : survey.items)
            if (item.e->shape != "coast")
                all.merge(item.box);
        if (!all.valid)
            all.include(camera.target);
        add(framed(camera, all, camera.yaw + 25, 48), "overview");
        std::map<string, Bounds> choices;
        if (source) {
            Delta diff(*source, s);
            for (auto &id : topChanges(s, diff.added))
                choices[id] = survey.boxes.at(id);
            for (auto &id : topChanges(s, diff.modified))
                choices[id] = survey.boxes.at(id);
            auto previous = geometry().boxes(*source, source->resolve(), true);
            for (auto &id : topChanges(*source, diff.removed))
                choices[id] = previous.at(id);
            for (auto &id : diff.modified)
                if (choices.contains(id) && !choices[id].valid)
                    choices[id] = previous.at(id);
        } else {
            for (auto &id : s.roots())
                choices[id] = survey.boxes.at(id);
        }
        for (int i = 0; i < 2; i++) {
            auto best = choices.end();
            float score = -1;
            for (auto it = choices.begin(); it != choices.end(); ++it) {
                auto &b = it->second;
                if (!b.valid)
                    continue;
                auto scale = length(b.hi - b.lo);
                if (scale > 100)
                    continue;
                float value = scale + (i ? length(middle(b) - poses[2].target) : 0);
                if (value > score) {
                    score = value;
                    best = it;
                }
            }
            if (best != choices.end()) {
                add(framed(camera, best->second, camera.yaw + (i ? 24 : -24), 20), best->first);
                choices.erase(best);
            } else {
                State side = camera;
                side.orbit(i ? 40 : -40, 12);
                add(side, i ? "right" : "left");
            }
        }
    }
};
inline double percentile(vector<double> values, double fraction) {
    check(!values.empty() && fraction > 0 && fraction <= 1, "Missing profile samples");
    std::sort(values.begin(), values.end());
    return values[size_t(std::ceil(fraction * values.size())) - 1];
}
} // namespace view::director
