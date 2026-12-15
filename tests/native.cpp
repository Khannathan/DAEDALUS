#include "../samples/switchyard/countdown.hpp"
#include "../samples/switchyard/replay.hpp"
#include <iostream>
using namespace yard;
#define check(b)                                                                                        \
    if (!(b)) {                                                                                         \
        std::cerr << #b << " failed at " << __LINE__ << "\n";                                           \
        return 1;                                                                                       \
    }
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    World timer;
    check(countdown(timer).band == Band::empty);
    timer.open = 40;
    int previous = 170;
    for (int t = 360; t >= 0; --t) {
        timer.tick = 400 - t;
        const auto b = countdown(timer);
        check(b.ticks == t && b.pixels <= previous && b.pixels >= previous - 1);
        check(b.pixels == (t ? std::max(1, int(std::round(t * 170. / 360.))) : 0));
        check(b.band == (!t ? Band::empty : t < 90 ? Band::red : t <= 180 ? Band::amber : Band::mint));
        previous = b.pixels;
    }
    timer.open = timer.tick;
    check(countdown(timer).pixels == 170);
    timer.step(Reset, false, false);
    check(countdown(timer).pixels == 0);
    const auto input = load(argv[1]);
    for (bool bad : {true, false})
        for (int rate : {30, 60, 120}) {
            World w;
            for (int k : input)
                w.step(k, (w.tick + 1) % (Hz / rate) == 0, bad);
            int length = w.close - w.open;
            std::cout << bad << " @ " << rate << " : " << length << " ticks. Exit " << w.finish << "\n";
            check(w.open > 0);
            check(std::abs(length - (bad ? 21600 / rate : 360)) <= (bad ? 3 : 0));
            check((w.finish >= 0) == (!bad || rate != 120));
            w.step(Reset, false, bad);
            check(w.tick == 0 && w.open < 0 && w.finish < 0);
        }
    World w;
    for (int i = 0; i < 800; i++)
        w.step(Left, false, false);
    check(w.x >= -4.55 && w.x < -4.4);
    for (int i = 0; i < 800; i++)
        w.step(Forward, false, false);
    check(w.y < -4.65);
    // A closing gate may push the ball clear. It must not wedge it in the collider.
    for (double pos : {1.35 - .805, 1.35 + .805}) {
        World door;
        door.y = pos;
        door.open = 0;
        door.tick = 359;
        door.step(0, true, false);
        check(!door.up() && std::abs(door.y - 1.35) > .81);
        auto y = door.y;
        door.step(y < 1.35 ? Back : Forward, true, false);
        check(door.y != y);
    }
    fs::create_directories(argv[2]);
    Frame f(1440, 810);
    f.draw(World{}, true);
    f.save(fs::path(argv[2]) / "view.bmp");
    replay(argv[1], argv[2]);
}
