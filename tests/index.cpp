#include "../studio/index.hpp"
#include <iostream>
using namespace intelligence;
void require(bool cond, const char *message) {
    if (!cond)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    fs::path here(argv[1]), tmp(argv[2]);
    fs::create_directories(tmp);
    auto db = tmp / "index.sqlite";
    fs::remove(db);
    vector<string> files = {"samples/switchyard/simulation.hpp", "tests/native.cpp",
                            "samples/switchyard/route.txt", "studio/app.ico", "tests/evidence.cpp"};
    string goal = "Check the gate's timing";
    {
        Catalog c(db, "task-A", "r1");
        c.refresh(here, files);
        require(c.files == 5, "file coverage");
        auto rankFiles = files;
        rankFiles.push_back("studio/desk.hpp");
        rankFiles.push_back("tests/index.cpp");
        c.refresh(here, rankFiles);
        auto top = c.find("gate duration");
        require(!top.empty() && top.front().path == "samples/switchyard/simulation.hpp",
                "timer lookup ranking");
        c.refresh(here, files); // Keep the isolation fixture independent of this test source.
        require(c.find("duration").size() > 0, "duration");
        auto text = brief(c, goal, "gate duration", "Author found a discrepancy", true, "No run", false);
        require(text.find("simulation.hpp:") != string::npos, "simulation match");
        require(text.find("tests/native.cpp") != string::npos, "test match");
        require(text.find("Do not edit") != string::npos && text.find("Author found") != string::npos,
                "handoff");
        c.save(goal, "Keep the route", "duration", "reviewer");
    }
    {
        Catalog fresh(db, "task-A", "r1");
        require(fresh.load().at(0) == goal, "restart");
        require(!fresh.find("duration").empty(), "persistent results");
        Catalog b(db, "task-B", "r1");
        require(b.load().empty() && b.find("duration").empty(), "project isolation");
        std::ofstream(tmp / "other.hpp") << "int duration = 777;\n";
        b.refresh(tmp, {"other.hpp"});
        require(b.find("duration").size() == 1 && fresh.find("777").empty(), "symbol isolation");
        Catalog next(db, "task-A", "r2");
        require(next.find("duration").empty(), "stale index");
        require(next.load().at(4) == "r1", "draft version");
        bool denied = false;
        try {
            next.refresh(tmp, {"../outside.hpp"});
        } catch (...) {
            denied = true;
        }
        require(denied && !fresh.find("duration").empty(), "rollback");
        std::ofstream(tmp / ".env") << "PASSWORD=SENSITIVE";
        next.refresh(tmp, {"other.hpp", ".env"});
        require(next.find("SENSITIVE").empty(), "exclude hidden files");
        require(fresh.find("duration").empty() && next.find("777").size() == 1, "revision refresh");
        std::ofstream(tmp / "other.hpp") << "int duration = 888;\n";
        next.refresh(tmp, {"other.hpp"});
        require(next.find("777").empty() && next.find("888").size() == 1, "uncommitted edit");
        std::cout
            << "Passed persistence, ranked lookup, handoff, isolation, freshness and traversal tests.\n";
    }
}
