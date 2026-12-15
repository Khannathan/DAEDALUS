#include "../studio/mission.hpp"
#include <filesystem>
#include <iostream>
#include <fstream>
using namespace quality;
template <class F> void refuse(F f) {
    try {
        f();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error("Invalid input accepted");
}
Run load(const char *p) {
    std::ifstream f(p, std::ios::binary);
    string bytes{std::istreambuf_iterator<char>(f), {}};
    return Run::decode(bytes);
}
int main(int argc, char **argv) try {
    string suite = argc > 1 ? argv[1] : "";
    if (suite == "protocol") {
        using namespace mission;
        Sources src = {{allowed[0], "old\n"}, {"QA", ""}};
        string edit = "FILE samples/switchyard/main.cpp\n<<<\nold\n===\nnew\n>>>\n";
        auto out = applyEdits(src, "CHECK onset text New feature\n" + edit);
        need(out.at("QA") == "CHECK onset text New feature\n" && out.at(allowed[0]) == "new\n",
             "Proposal lost");
        refuse([&] { applyEdits(src, edit); });
        for (string bad : {"CHECK reset ticks 361", "CHECK onset text ", "CHECK reverse warning 2",
                           "CHECK x pixels 0", "CHECK before exec anything",
                           "CHECK opened ticks 1\nCHECK opened ticks 1", "CHECK fixture gate 1",
                           "CHECK reverse warning 0\nFILE tests/native.cpp", "CHECK onset text <img>"}) {
            refuse([&] { applyEdits(src, bad + "\n" + edit); });
        }
        refuse([&] {
            applyEdits(src, "CHECK onset ticks 120\nFILE tests/native.cpp\n<<<\nx\n===\ny\n>>>");
        });
        refuse([] { Run::decode("PEAK_KIB 0"); });
    } else {
        need(argc > 2, "Supply frames.txt");
        auto sample = load(argv[2]);
        auto rules = parse("CHECK reverse warning 0\nCHECK onset text Closing soon\nCHECK reset gate "
                           "0\nCHECK paused paused 1\n");
        if (suite == "rehearsal") {
            need(argc == 4, "Supply a reference capture");
            auto old = load(argv[3]);
            auto outcome = evaluate(sample, &old, true, {}, parse("CHECK onset text REHEARSAL"));
            std::cout << outcome.summary();
            need(outcome.pass() && outcome.summary().find("FAIL -> PASS") != string::npos,
                 "Rehearsal evidence did not distinguish revisions");
        } else if (suite == "compare") {
            need(argc == 4, "Supply a reference capture");
            auto old = load(argv[3]);
            auto first = evaluate(old, nullptr, true, {}, {});
            auto last = evaluate(sample, &old, true, {}, rules);
            std::cout << first.summary() << last.summary();
            need(first.failures.size() == 2 && first.failures.front().starts_with("reverse-") &&
                     last.pass() && last.summary().find("FAIL -> PASS") != string::npos,
                 "Wrong verdict");
        } else if (suite == "regression") {
            auto result = evaluate(sample, nullptr, true, rules, {});
            std::cout << result.summary();
            need(result.pass(), "Sample failed QA");
            need(sample.rows[4].ticks == 120 && sample.rows[4].warning && sample.rows[6].pixels == 1,
                 "edge");
        } else if (suite == "tamper") {
            auto bad = sample;
            bad.rows[13].warning = 1;
            need(!evaluate(bad, &sample, true, {}, {}).pass(), "Reversal regression missed");
            bad = sample;
            bad.rows[4].pixels--;
            need(!evaluate(bad, nullptr, true, {}, {}).pass(), "Width regression missed");
            bad = sample;
            bad.rows[4].labels.clear();
            need(!evaluate(bad, &sample, true, rules, {}).pass(), "Inherited assertion lost");
            need(!evaluate(sample, nullptr, true, {}, parse("CHECK reset text Missing")).pass(),
                 "False positive");
            need(evaluate(sample, &sample, true, {}, rules).summary().find("Coverage only") !=
                     string::npos,
                 "No distinction between red-green and coverage");
        } else
            throw std::runtime_error("Unknown suite");
    }
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
}
