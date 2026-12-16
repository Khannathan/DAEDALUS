#pragma once
#include "../studio/runner.hpp"
namespace view::director {
// Same sign-in checks, routing guard and supervised processes as Switchyard.
// Each invocation uses its own empty working directory, never the user's project.
inline fs::path historyRoot() {
    wchar_t root[MAX_PATH]{};
    check(SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, root)),
          "Cannot locate local data");
    if (desk::project.empty())
        desk::project = fs::path(root) / "DAEDALUS" / "SceneMissions";
    auto dir = desk::local();
    fs::create_directories(dir);
    return dir;
}
inline void png(const Evidence &e, const fs::path &file) {
    lab::Imaging images;
    check(e.pixels.size() == 800 * 450 * 4, "Invalid capture");
    auto data = e.pixels;
    for (size_t i = 0; i < data.size(); i += 4)
        std::swap(data[i], data[i + 2]);
    const CLSID encoder = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    Gdiplus::Bitmap image(800, 450, 800 * 4, PixelFormat32bppRGB, data.data());
    check(image.Save(file.c_str(), &encoder, nullptr) == Gdiplus::Ok, "Cannot create reference PNG");
}
inline string invoke(Mission &m, bool codex, bool author, const fs::path &call, const fs::path &base,
                     const fs::path &tested) {
    control::checkRoutes();
    const auto exe = workspace::client(codex);
    auto name = mission::provider(codex);
    check(!exe.empty(), name + " executable missing from PATH");
    auto cwd = call / "work";
    check(fs::create_directory(cwd), "Cannot create provider workspace");
    auto auth = call / "login.tmp";
    m.log(name + " / checking subscription sign-in");
    try {
        desk::exec(exe, codex ? L"login status" : L"auth status", cwd, 40, auth);
        bool ok = mission::authenticated(codex, desk::read(auth));
        fs::remove(auth);
        check(ok, "Sign-in unavailable");
    } catch (...) {
        std::error_code ec;
        fs::remove(auth, ec);
        throw std::runtime_error("Verify subscription login in " + name);
    }
    m.checkpoint();
    std::wstring args;
    if (codex) {
        args =
            L"exec --skip-git-repo-check --ephemeral --sandbox read-only --image " + desk::quote(base);
        if (!author)
            args += L" --image " + desk::quote(tested);
        args += L" -";
    } else
        args = L"-p --output-format text --tools \"\" --strict-mcp-config --no-session-persistence";
    m.log(name + (author ? " / drafting patch" : " / checking proposal") +
          (codex ? " with PNG evidence" : " with structured evidence"));
    auto out = call / "output.txt", err = call / "diagnostics.txt";
    try {
        desk::exec(exe, args, cwd, 900, out, call / "prompt.txt", err);
    } catch (const desk::Stop &) {
        if (mission::quota(desk::read(out) + "\n" + desk::read(err)))
            throw std::runtime_error("Usage limit reached. Resume after renewal.");
        throw std::runtime_error(name + " failed. See Files for diagnostics.");
    }
    auto result = desk::read(out);
    if (mission::quota(result) && result.find("DPATCH 1") == string::npos &&
        result.find("PASS") == string::npos)
        throw std::runtime_error("Usage limit reached. Resume after renewal.");
    return result;
}
} // namespace view::director
