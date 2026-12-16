#pragma once
#include "../studio/runner.hpp"
#include "vision.hpp"
#include <random>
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
inline string png(const Pixels &pixels, const fs::path &file, bool stamp = true) {
    lab::Imaging images;
    int width = stamp ? 1600 : 800, height = stamp ? 900 : 450;
    check(pixels.size() == size_t(width * height * 4), "Invalid capture");
    auto data = pixels;
    for (size_t i = 0; i < data.size(); i += 4)
        std::swap(data[i], data[i + 2]);
    const CLSID encoder = {0x557cf406, 0x1a04, 0x11d3, {0x9a, 0x73, 0, 0, 0xf8, 0x1e, 0xf3, 0x2e}};
    Gdiplus::Bitmap image(width, height, width * 4, PixelFormat32bppRGB, data.data());
    auto code = std::to_string(10000 + std::random_device{}() % 90000);
    if (stamp) {
        Gdiplus::Graphics g(&image);
        Gdiplus::SolidBrush dark(Gdiplus::Color(255, 11, 18, 26)),
            light(Gdiplus::Color(255, 255, 255, 255));
        Gdiplus::Font font(L"Segoe UI", 24, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        g.FillRectangle(&dark, 0, 0, 95, 35);
        check(g.DrawString(wide(code).c_str(), -1, &font, Gdiplus::PointF(5, 1), &light) == Gdiplus::Ok,
              "Image label failed");
    }
    check(image.Save(file.c_str(), &encoder, nullptr) == Gdiplus::Ok, "Cannot create reference PNG");
    return code;
}
inline string invoke(Mission &m, bool codex, bool author, const fs::path &call, const fs::path &base,
                     const fs::path &tested, const string &codes, bool textOnly) {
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
    auto input = call / "request.txt";
    auto prompt = desk::read(call / "prompt.txt");
    vector<fs::path> files;
    if (!textOnly) {
        files.push_back(base);
        if (!tested.empty())
            files.push_back(tested);
        prompt += tested.empty()
                      ? "\nAttached: original scene, four views."
                      : "\nAttached in order: matched original, then proposed, four views each.";
        prompt +=
            " If readable include one comment line '# SEEN ' followed by the upper-left numeric "
            "label(s) separated by one space in attachment order, after scene.require for protocols or "
            "before the verdict for reviews. Never guess. Report any missing images in your review.";
    } else
        prompt += "\nExplicit text-only mode. No images supplied.";
    bool stream = !codex && !textOnly;
    if (codex) {
        args = L"exec --skip-git-repo-check --ephemeral --sandbox read-only";
        for (auto &file : files)
            args += L" --image " + desk::quote(file);
        args += L" -";
    } else {
        args = L"-p --tools \"\" --strict-mcp-config --no-session-persistence";
        args += stream ? L" --input-format stream-json --output-format stream-json --verbose"
                       : L" --output-format text";
    }
    vector<string> images;
    string status = name + " / " + (author ? "author" : "reviewer") + "\n";
    for (auto &file : files) {
        auto bytes = fs::file_size(file);
        check(bytes > 8 && bytes <= 5000000, "Unsupported PNG size");
        status += file.filename().string() + " / " + std::to_string(bytes) + " bytes\n";
        if (stream)
            images.push_back(desk::read(file));
    }
    store(call / "attachments.txt", status + (textOnly ? "Text only\n" : "Prepared for client\n"));
    store(input, stream ? claudeInput(prompt, images) : prompt);
    struct Cleanup {
        fs::path file;
        ~Cleanup() {
            std::error_code ec;
            fs::remove(file, ec);
        }
    } cleanup{input};
    m.log(name + (author ? " / drafting" : " / reviewing") +
          (textOnly         ? " / text only"
           : tested.empty() ? " / 4 views"
                            : " / 4 matched pairs"));
    auto out = call / "output.txt", err = call / "diagnostics.txt";
    try {
        desk::exec(exe, args, cwd, 900, out, input, err);
    } catch (const desk::Stop &) {
        if (mission::quota(desk::read(out) + "\n" + desk::read(err)))
            throw std::runtime_error("Usage limit reached. Resume after renewal.");
        throw std::runtime_error(
            name + " failed. See Files for diagnostics. You can select Text only before Resume.");
    }
    check(fs::file_size(out) <= 33554432, "Oversized client stream");
    auto raw = desk::read(out);
    auto result = stream ? claudeReply(raw) : raw;
    auto outcome = textOnly                 ? "Text only"
                   : receipt(result, codes) ? "Image labels confirmed"
                                            : "Image receipt unconfirmed";
    store(call / "delivery.txt", status + outcome + "\n");
    m.log(name + " / " + outcome);
    if (mission::quota(result) && result.find("DPATCH 1") == string::npos &&
        result.find("PASS") == string::npos)
        throw std::runtime_error("Usage limit reached. Resume after renewal.");
    return result;
}
} // namespace view::director
