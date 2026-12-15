#include "vk.hpp"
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
void save(const fs::path &dir, const State &s, const Renderer &r, const Pixels &pixels) {
    auto [w, h] = r.size;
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
    write(dir / "frame.bmp", bmp);
    write(dir / "view.dview", s.encode());
    std::ostringstream out;
    out << R"({"version":1,"ok":true,"scene":"Meridian","api":"Vulkan","device":)"
        << quote(r.props.deviceName) << ",\"deviceType\":" << r.props.deviceType << ",\"width\":" << w
        << ",\"height\":" << h << ",\"samples\":" << r.samples << ",\"triangles\":" << r.vertexCount / 3
        << ",\"rgbaFnv1a64\":\"" << std::hex << std::setfill('0') << std::setw(16) << hash << "\"}\n";
    write(dir / "result.json", out.str());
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
    std::cout << "Meridian Vulkan PASS on " << r.props.deviceName << " / " << r.samples << " samples\n";
    return 0;
}
int batch(const vector<fs::path> &args) try {
    if (args.size() == 1 && args[0] == "--self-test")
        return selftest();
    bool validate = !args.empty() && args[0] == "--validate";
    check((args.size() == 3 && (validate || args[0] == "--run")) ||
              (args.size() == 5 && args[0] == "--run"),
          "Usage: Viewport --run input.dview NEW_FOLDER [width height] or --validate input.dview "
          "NEW_FOLDER");
    auto dir = args[2];
    check(fs::create_directory(dir), "Choose an unused output folder");
    try {
        Session s;
        s.load(args[1]);
        if (validate) {
            write(dir / "view.dview", s.current.encode());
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
        int w = args.size() == 5 ? dimension(args[3]) : 1280,
            h = args.size() == 5 ? dimension(args[4]) : 720;
        check(w * h <= 16777216, "Capture exceeds 16 megapixels");
        Mesh mesh;
        Renderer r;
        r.open(mesh);
        r.resize(w, h);
        save(dir, s.current, r, r.render(s.current, true));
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
