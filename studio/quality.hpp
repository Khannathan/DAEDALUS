#pragma once
#include <cstring>
#include "desk.hpp"
#include <objidl.h>
#ifdef _MSC_VER
using std::max;
using std::min;
#endif
#include <gdiplus.h>
namespace lab {
using namespace desk;
using namespace quality;
using workspace::narrow;
using workspace::unicode;
struct Imaging {
    ULONG_PTR token{};
    Imaging() {
        Gdiplus::GdiplusStartupInput config;
        need(Gdiplus::GdiplusStartup(&token, &config, nullptr) == Gdiplus::Ok, "GDI+ startup failed");
    }
    ~Imaging() { Gdiplus::GdiplusShutdown(token); }
};
using Progress = std::function<void(string)>;
inline fs::path folder(const string &qid) {
    need(valid(qid), "No local QA report for this revision.");
    auto p = local() / "quality" / qid;
    plain(p);
    return p;
}
inline void compareAllowed(const fs::path &tree, const string &base, const string &tip) {
    need(revision(base) && revision(tip), "Invalid QA revision.");
    auto raw = git(tree, L"diff --no-renames --name-only " + wide(base) + L" " + wide(tip) + L" --");
    std::istringstream lines(raw);
    string name;
    while (std::getline(lines, name))
        need(std::find(mission::allowed.begin(), mission::allowed.end(), name) != mission::allowed.end(),
             "Protected file changed: " + name);
    need(git(tree, L"rev-parse HEAD") == tip && git(tree, L"status --porcelain").empty(),
         "QA requires the clean task revision.");
}
inline void buildProbe(const fs::path &source, const fs::path &b, const fs::path &out, Progress note) {
    auto cmake = tool(L"cmake.exe");
    auto harness = root() / "source" / "qa";
    plain(harness);
    plain(b);
    plain(out);
    fs::create_directories(b);
    fs::create_directories(out);
    note("Building Studio HUD checks / " + out.filename().string());
    exec(cmake,
         L"-S " + quote(harness) + L" -B " + quote(b) + L" -DGAME:PATH=" + quote(source) +
             L" -DCMAKE_BUILD_TYPE=Release",
         source, 150, b / "configure.log");
    exec(cmake, L"--build " + quote(b) + L" --config Release --target HudProbe", source, 300,
         b / "compile.log");
    note("Capturing both cameras / 11 states");
    exec(b / "HudProbe.exe", quote(out), source, 180, b / "probe.log");
}
inline string image(const fs::path &dir, const string &name) {
    auto bmp = dir / (name + ".bmp");
    plain(bmp);
    const auto size = 1280 * 720 * 4;
    need(fs::file_size(bmp) == 54 + size, "Incomplete HUD capture.");
    auto data = read(bmp);
    need(data.size() == 54 + size && data.starts_with("BM"), "Invalid HUD capture.");
    string rgb = data.substr(54);
    // Encode the fixed-size top-down GDI frame without interpreting file-controlled dimensions.
    const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    Gdiplus::Bitmap shot(1280, 720, 1280 * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE *>(rgb.data()));
    need(shot.Save((dir / (name + ".png")).c_str(), &png, nullptr) == Gdiplus::Ok,
         "PNG capture failed.");
    fs::remove(bmp);
    return rgb;
}
inline string metrics(const Run &run) {
    std::ostringstream s;
    s << std::fixed << std::setprecision(2) << run.median() / 1000. << " ms median capture   /   ";
    if (run.peak)
        s << run.peak / 1024. << " MiB peak working set";
    else
        s << "memory unavailable";
    return s.str();
}
struct Audit {
    string id, verdict, report;
    bool pass() const { return verdict == "PASS"; }
};
inline Audit measure(const mission::State &s, const fs::path &tree, const fs::path &dir,
                     const fs::path &build, string runId, string tests, string scores, string proposed,
                     bool solo, Progress note, ULONGLONG started) {
    compareAllowed(tree, s.base, s.tip);
    need(baseline() == s.base, "Accepted revision changed. Start a fresh comparison.");
    auto protectedRules = vault::inherited(local());
    auto kept = parse(protectedRules, 4096), added = parse(proposed);
    auto qid = id();
    auto q = folder(qid);
    need(!fs::exists(q), "Duplicate report identifier.");
    auto path = q / "tested", ref = q / "accepted";
    fs::create_directories(path);
    Run prior;
    fs::path baseTree = tree;
    if (!solo) {
        string name = newTask(false, false);
        baseTree = local() / "tasks" / name;
        compareAllowed(baseTree, s.base, s.base);
        buildProbe(baseTree, build / "base-probe", ref, note);
        compareAllowed(baseTree, s.base, s.base);
        prior = Run::decode(read(ref / "frames.txt"));
    }
    buildProbe(tree, build / "test-probe", path, note);
    compareAllowed(tree, s.base, s.tip);
    auto run = Run::decode(read(path / "frames.txt"));
    auto warning = [](const fs::path &p) {
        return read(p / "samples/switchyard/main.cpp").find("Closing soon") != string::npos;
    };
    auto result = evaluate(run, solo ? nullptr : &prior,
                           warning(baseTree) || warning(tree) || (!solo && prior.rows.at(4).warning) ||
                               run.rows.at(4).warning,
                           kept, added);
    std::istringstream timings(scores);
    for (auto hz : {30, 60, 120}) {
        int fps, ticks, exit;
        need(bool(timings >> fps >> ticks >> exit) && fps == hz, "Replay measurements missing.");
        if (ticks != 360)
            result.failures.push_back("Gate duration changed at " + std::to_string(fps) + " FPS.");
        if (exit != 418)
            result.notes.push_back("Exit tick differs from the original 418 at " + std::to_string(fps) +
                                   " FPS.");
    }
    if (!solo && added.empty())
        result.failures.push_back("Add CHECK lines before FILE edits.");
    if (!solo && proposed != read(dir / "qa-checks"))
        throw std::runtime_error("Test proposal changed.");
    for (auto &f : run.rows)
        if (f.id == "onset-follow" && f.warning)
            note("Closing soon visible at 120 ticks");
    if (!solo && prior.median() > 0 && run.median() > prior.median() * 1.2)
        result.notes.push_back("Median capture cost rose by more than 20%. Retest on the same machine.");
    note("Comparing HUD pixels and saving PNG evidence");
    Imaging codec;
    std::ostringstream changes;
    int changed = 0;
    string follow;
    for (auto &row : run.rows) {
        if (cancel)
            throw Stop{L"QA cancelled"};
        auto pixels = image(path, row.id);
        if (row.id.ends_with("-follow"))
            follow = pixels;
        else if (follow == pixels)
            result.failures.push_back(row.id + " / identical camera images");
        if (!solo) {
            auto old = image(ref, row.id);
            int count = 0;
            for (size_t i = 0; i < pixels.size(); i += 4)
                if (std::memcmp(pixels.data() + i, old.data() + i, 3))
                    ++count;
            if (count) {
                ++changed;
                changes << row.id << "   " << count << " pixels changed\n";
            }
        }
    }
    std::ostringstream body;
    body << result.summary() << "\n"
         << (solo     ? "Accepted game"
             : s.demo ? "Rehearsal / scripted edit"
                      : "Mission candidate")
         << "   " << s.tip << "\n";
    if (!solo)
        body << "Compared with   " << s.base << "\n"
             << "Author   " << (s.demo ? "script" : mission::provider(s.codex)) << "   /   Reviewer   "
             << (s.demo ? "simulation" : mission::provider(!s.codex)) << "   /   Corrections   "
             << s.repairs << "\n";
    if (!solo)
        body << "Objective   " << read(dir / "goal.txt") << "\n";
    body << "Studio   " << DAEDALUS_REV << "\nRun   " << runId << "   /   QA   " << qid << "\n"
         << "Build through capture   " << (GetTickCount64() - started) / 1000. << " s\n"
         << "22 offscreen HUD frames   /   11 states   /   2 cameras\n"
         << "361 countdown values at each of 30, 60 and 120 FPS. Both reset paths and pause redraw "
            "checked.\n"
         << "Tested   " << metrics(run) << "\n";
    if (!solo)
        body << "Accepted   " << metrics(prior) << "\n"
             << changed << " of 22 frames differ\n"
             << changes.str();
    body << "Capture times include drawing and readback. Live frame rate and pause timing require "
            "playtesting.\n"
         << "Check spacing, readability, movement and intentional visual changes before approval.\n\n"
         << "Replay   /   FPS, gate ticks, exit tick\n"
         << scores << "\nCTest\n"
         << tests;
    auto report = body.str();
    string verdict = result.pass() ? "PASS" : "FAIL";
    write(q / "report.txt", report);
    write(q / "revision", s.tip);
    write(q / "verdict", verdict);
    need(protectedRules == vault::inherited(local()), "Protected tests changed during verification.");
    if (!solo)
        write(q / "mission", dir.filename().string());
    write(q / "protected.txt", protectedRules);
    write(q / "proposed.txt", proposed);
    write(local() / "last-qa", qid);
    if (!solo) {
        write(dir / "qa-run", qid);
        write(dir / "qa-files", vault::evidenceSeal(q));
    }
    note("QA " + verdict + " / " + qid);
    return {qid, verdict, report};
}
} // namespace lab
