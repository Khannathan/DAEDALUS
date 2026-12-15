#include "../studio/report.hpp"
#include <iostream>
namespace fs = std::filesystem;
bool rejects(const fs::path &dir) {
    try {
        report::Score::read(dir);
        return false;
    } catch (...) {
        return true;
    }
}
int main(int argc, char **argv) {
    if (argc != 2)
        return 1;
    fs::path d(argv[1]);
    auto a = report::Score::read(d / "before"), b = report::Score::read(d / "after");
    if (a.pass() || !b.pass() || a.ticks != std::array<int, 3>{720, 360, 180} || a.end[2] != -1 ||
        b.ticks != std::array<int, 3>{360, 360, 360} || b.end != std::array<int, 3>{418, 418, 418})
        return 2;
    auto bad = d / "corrupt";
    fs::create_directories(bad);
    for (auto name : {"events.csv", "results.tsv", "gate.bmp"})
        fs::copy_file(d / "after" / name, bad / name, fs::copy_options::overwrite_existing);
    {
        std::ofstream o(bad / "results.tsv");
        o << "30 359 418\n60 360 418\n120 360 418\n";
    }
    if (!rejects(bad))
        return 3;
    fs::copy_file(d / "after" / "results.tsv", bad / "results.tsv",
                  fs::copy_options::overwrite_existing);
    fs::resize_file(bad / "gate.bmp", 200);
    if (!rejects(bad))
        return 4;
    fs::remove(bad / "events.csv");
    if (!rejects(bad))
        return 5;
    std::cout << "Scores, event logs, negative cases and BMP size OK\n";
}
