#include "vk.hpp"
#include "gizmo.hpp"
#include "navigation.hpp"
#include <chrono>
namespace view {
using Pixels = vector<unsigned char>;
string quote(const string &in) {
    string r = "\"";
    for (unsigned char c : in) {
        if (c == '"' || c == '\\')
            r += '\\';
        r += c < 32 ? ' ' : char(c);
    }
    return r + '"';
}
void write(const fs::path &file, const string &data) {
    std::ofstream f(file, std::ios::binary);
    f.write(data.data(), data.size());
    f.close();
    check(bool(f), "Could not save " + file.filename().string());
}
void snapshot(const fs::path &dir, const Scene &s) {
    write(dir / "view.dview", s.camera.encode());
    write(dir / "scene.dscene", s.encode());
    write(dir / "entities.json", s.report());
    write(dir / "spatial.json", geometry().report(s));
}
uint64_t writeBitmap(const fs::path &file, uint32_t w, uint32_t h, const Pixels &pixels) {
    check(pixels.size() == size_t(w) * h * 4, "Incomplete Vulkan frame");
    string bmp = "BM";
    auto word = [&](uint32_t x, int n = 4) {
        while (n--) {
            bmp += char(x & 255);
            x >>= 8;
        }
    };
    word(uint32_t(pixels.size() + 54));
    word(0);
    word(54);
    word(40);
    word(w);
    word(0u - h);
    word(1, 2);
    word(32, 2);
    word(0);
    word(uint32_t(pixels.size()));
    for (int i = 0; i < 4; i++)
        word(0);
    bmp.reserve(54 + pixels.size());
    uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        for (int j : {2, 1, 0, 3})
            bmp += char(pixels[i + j]);
        for (int j = 0; j < 4; j++)
            hash = (hash ^ pixels[i + j]) * 1099511628211ull;
    }
    write(file, bmp);
    return hash;
}
void save(const fs::path &dir, const Scene &s, const Renderer &r, const Pixels &pixels) {
    auto [w, h] = r.size;
    auto hash = writeBitmap(dir / "frame.bmp", w, h, pixels);
    snapshot(dir, s);
    std::ostringstream out;
    out << R"({"version":1,"ok":true,"scene":"Meridian","api":"Vulkan","device":)"
        << quote(r.props.deviceName) << ",\"deviceType\":" << r.props.deviceType << ",\"width\":" << w
        << ",\"height\":" << h << ",\"samples\":" << r.samples << ",\"triangles\":" << r.vertexCount / 3
        << ",\"rgbaFnv1a64\":\"" << std::hex << std::setfill('0') << std::setw(16) << hash << "\"}\n";
    write(dir / "result.json", out.str());
}
} // namespace view
#include "evidence.hpp"
namespace view {
string continuity(const Scene &s, const fs::path &dir) {
    check(fs::create_directory(dir), "Choose an unused continuity folder");
    auto file = dir / "before.dscene";
    auto before = s.encode();
    director::store(file, before);
    Editor e;
    e.current = parseScene(readScene(file), {}, false);
    check(e.current.encode() == before && e.current.protectedIds == s.protectedIds,
          "Reload changed the scene");
    auto trial = "scene.require " + s.fingerprint() + "\n";
    if (s.nodes.size() < entityLimit) {
        string id = "continuity";
        for (int n = 1; s.has(id); n++)
            id = "continuity" + std::to_string(n);
        trial += "entity.add " + id + " - cube \"Continuity probe\"";
    } else
        trial += "grid.set " + std::to_string(!s.camera.grid);
    director::store(dir / "trial.dpatch", "DPATCH 1\n" + trial + "\nscene.end\n");
    e.patch(trial);
    auto edited = e.current.encode();
    check(edited != before, "Continuity edit missing");
    e.apply("undo");
    check(e.current.encode() == before, "Undo mismatch");
    e.apply("redo");
    check(e.current.encode() == edited, "Redo mismatch");
    e.apply("undo");
    director::store(dir / "restored.dscene", e.current.encode());
    auto restored = parseScene(readScene(dir / "restored.dscene"), {}, false);
    check(restored.encode() == before, "Recovery mismatch");
    Renderer r;
    r.open(geometry().mesh);
    r.resize(800, 450);
    r.setScene(s);
    auto initial = r.render(s.camera, true);
    r.setScene(restored);
    auto replay = r.render(restored.camera, true);
    check(!initial.empty() && initial == replay, "Restored image mismatch");
    writeBitmap(dir / "restored.bmp", 800, 450, replay);
    auto result = "{\"ok\":true,\"revision\":" + escaped(s.fingerprint()) +
                  ",\"entities\":" + std::to_string(s.nodes.size()) +
                  ",\"locks\":" + std::to_string(s.protectedIds.size()) + ",\"pixelsMatch\":true}\n";
    director::store(dir / "continuity.json", result);
    return result;
}
int selftest() {
    Mesh mesh;
    Renderer r;
    r.open(mesh);
    r.resize(640, 360);
    Session s;
    auto a = r.render(s.current, true);
    check(a.size() == 640 * 360 * 4, "Invalid render size");
    int low = 0, high = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
        low += a[i] < 100;
        high += a[i] > 180;
    }
    check(low > 2000 && high > 2000, "Blank or low contrast frame");
    check(r.render(s.current, true) == a, "Non-repeatable frame");
    Scene selected = Scene::meridian();
    selected.select("lens");
    auto old = a;
    for (auto tool : {Tool::Move, Tool::Rotate, Tool::Scale}) {
        Overlay handles(selected, 640, 360, Tools{tool, false});
        auto current = r.render(s.current, true, handles.vertices);
        check(current != a && current != old, "Missing editor overlay");
        old = std::move(current);
    }
    check(a == r.render(s.current, true), "Handles leaked into capture");
    s.apply("light.set 2");
    check(r.render(s.current, true) != a, "Lighting unchanged");
    s.apply("undo");
    s.apply("camera.orbit 20 -5");
    check(r.render(s.current, true) != a, "Camera unchanged");
    r.resize(332, 421);
    check(r.render(s.current, true).size() == 332 * 421 * 4, "Resize failed");
    r.resize(640, 360);
    s.apply("undo");
    check(a == r.render(s.current, true), "Restore failed");
    // Exercise a full drag on the same render targets without changing scene instances.
    Editor orbit;
    Navigation input;
    input.begin(Gesture::Orbit, 0, 0);
    for (int step = 1; step <= 6; ++step) {
        input.move(orbit, step * 25, step * 4, 0, Navigation::Clock::now());
        check(a != r.render(orbit.current.camera, true), "Orbit did not change the frame");
    }
    input.finish(0, Navigation::Clock::now());
    orbit.apply("undo");
    check(a == r.render(orbit.current.camera, true), "Drag undo did not restore pixels");
    // Exercise the same instance buffer between frames as the live inspector.
    Editor changes;
    changes.patch("entity.visible instrument 0");
    r.setScene(changes.current);
    check(a != r.render(s.current, true), "Hidden instrument still present");
    changes.apply("undo");
    r.setScene(changes.current);
    check(a == r.render(s.current, true), "Scene undo changed the render");
    changes.patch("entity.turn instrument 40\ntime.set 1");
    r.setScene(changes.current);
    check(a != r.render(s.current, true), "No change from turntable transform");
    std::cout << "Meridian Vulkan PASS on " << r.props.deviceName << " / " << r.samples << " samples\n";
    return 0;
}
int batch(const vector<fs::path> &args) try {
    if (args.size() == 1 && args[0] == "--self-test")
        return selftest();
    if ((args.size() == 3 || args.size() == 4) && args[0] == "--survey") {
        auto s = parseScene(readScene(args[1]), {}, false);
        auto report = args.size() == 3 ? Survey(s).report() : queryScene(s, readScene(args[2]));
        check(fs::create_directory(args.back()), "Choose an unused survey folder");
        write(args.back() / "survey.json", report);
        return 0;
    }
    if (args.size() == 3 && args[0] == "--continuity") {
        std::cout << continuity(parseScene(readScene(args[1]), {}, false), args[2]);
        return 0;
    }
    if (args.size() == 4 && args[0] == "--compare") {
        auto base = parseScene(readScene(args[1]), {}, false);
        auto proposal = director::validate(base, readScene(args[2]));
        auto dir = args[3];
        check(fs::create_directory(dir), "Choose an unused comparison folder");
        check(fs::create_directory(dir / "original") && fs::create_directory(dir / "proposed"),
              "Cannot prepare evidence folders");
        auto original = director::capture(base, dir / "original", nullptr);
        auto tested = director::capture(proposal, dir / "proposed", &base);
        director::Delta diff(base, proposal);
        director::store(dir / "changes.txt", diff.report());
        director::store(dir / "comparison.txt",
                        "Offline comparison only / no independent review or approval\nOriginal / " +
                            original.stats + "\nProposed / " + tested.stats + "\n" +
                            director::changes(original, tested) + "\n" + tested.views + "\n");
        director::store(dir / "comparison.json",
                        "{\"base\":" + escaped(base.fingerprint()) +
                            ",\"proposed\":" + escaped(proposal.fingerprint()) +
                            ",\"added\":" + std::to_string(diff.added.size()) +
                            ",\"modified\":" + std::to_string(diff.modified.size()) + ",\"removed\":" +
                            std::to_string(diff.removed.size()) + ",\"approved\":false}\n");
        return 0;
    }
    if (args.size() == 3 && args[0] == "--profile") {
        auto scene = parseScene(readScene(args[1]), {}, false);
        check(fs::create_directory(args[2]), "Choose an unused profile folder");
        director::capture(scene, args[2], nullptr);
        return 0;
    }
    if (args.size() == 3 && args[0] == "--rehearse") {
        director::Mission m;
        m.publish = [](string msg) { std::cout << msg; };
        m.render = [&](const Scene &s, const fs::path &d) {
            return director::capture(s, d, m.stage == director::Stage::inspect ? nullptr : &m.base);
        };
        m.create(parseScene(readScene(args[1]), {}, false), args[2], "Add two violet navigation lights",
                 true, true, 0);
        m.run();
        check(m.stage == director::Stage::ready, "Rehearsal failed");
        return 0;
    }
    bool patch = !args.empty() && (args[0] == "--apply" || args[0] == "--check");
    bool validate = !args.empty() && (args[0] == "--validate" || args[0] == "--check");
    size_t index = patch ? 3 : 2;
    check((args.size() == index + 1 || (args.size() == index + 3 && !validate)) &&
              (patch || validate || args[0] == "--run"),
          "Viewport --run|--validate SCENE_OR_VIEW NEW_DIR or --apply|--check SCENE PATCH NEW_DIR. "
          "Optional width height for rendering.");
    auto dir = args[index];
    check(fs::create_directory(dir), "Choose an unused output folder");
    try {
        Editor editor;
        auto input = readScene(args[1]);
        if (input.starts_with("DPATCH "))
            throw std::runtime_error("Use a scene or view as input");
        editor.read(input);
        if (patch)
            editor.commit(parseScene(readScene(args[2]), editor.current, true));
        const auto &s = editor.current;
        if (validate) {
            snapshot(dir, s);
            write(dir / "result.json", "{\"version\":1,\"ok\":true,\"validated\":true}\n");
            return 0;
        }
        auto dimension = [](const fs::path &p) {
            auto a = p.string();
            check(a.size() <= 4 && a.find_first_not_of("0123456789") == string::npos, "Invalid size");
            int x = std::stoi(a);
            check(x >= 64 && x <= 8192, "Size outside 64..8192");
            return x;
        };
        int w = args.size() == index + 3 ? dimension(args[index + 1]) : 1280,
            h = args.size() == index + 3 ? dimension(args[index + 2]) : 720;
        check(w * h <= 16777216, "Capture exceeds 16 megapixels");
        Mesh mesh;
        Renderer r;
        r.open(mesh);
        r.setScene(s);
        r.resize(w, h);
        save(dir, s, r, r.render(s.camera, true));
        return 0;
    } catch (const std::exception &e) {
        write(dir / "result.json", "{\"version\":1,\"ok\":false,\"error\":" + quote(e.what()) + "}\n");
        throw;
    }
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
} // namespace view
#ifdef _WIN32
#include "window.hpp"
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) try {
    int n = 0;
    auto list = CommandLineToArgvW(GetCommandLineW(), &n);
    view::check(list != nullptr, "Cannot read arguments");
    std::vector<std::filesystem::path> args(list + 1, list + n);
    LocalFree(list);
    if (!args.empty())
        return view::batch(args);
    SetProcessDPIAware();
    view::Window app;
    app.run(instance);
    return 0;
} catch (const std::exception &e) {
    MessageBoxA(nullptr, e.what(), "DAEDALUS / Vulkan viewport", MB_ICONERROR);
    return 1;
}
#else
int main(int argc, char **argv) {
    return view::batch({argv + 1, argv + argc});
}
#endif
