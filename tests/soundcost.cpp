#include "sound.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <string_view>

using namespace fly;

namespace {
double cpu() {
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec + 1.e-9 * t.tv_nsec;
}
} // namespace

int main(int argc, char **argv) {
    const bool piston = argc == 2 && std::string_view(argv[1]) == "traveler";
    if (argc != 1 && !piston) {
        std::fprintf(stderr, "Usage: soundcost [traveler]\n");
        return 2;
    }
    using Clock = std::chrono::steady_clock;
    constexpr int frames = 256;
    constexpr int passes = 20000;
    std::array<double, passes> us;
    std::array<float, 2 * frames> block;
    Sound sound(piston ? Powerplant::traveler : Powerplant::wyvern);
    SoundState s{.rpm = 1200, .power = .7f, .speed = 125, .load = 1};
    for (int i = 0; i < 256; ++i) {
        sound.render(s, block.data(), frames);
    }
    double sum = 0;
    double start = cpu();
    for (int i = 0; i < passes; ++i) {
        float a = std::sin(i * .013f), b = std::sin(i * .031f);
        s.power = .5f + .5f * a;
        s.rpm = 1200 + 31 * std::max(0.f, 10 * s.power - 9);
        s.speed = 128 + 65 * a;
        s.load = 2 + 3 * b;
        s.alpha = .19f + .15f * a;
        s.separation = std::max(0.f, b);
        s.roll = 1.68f * b;
        s.brake = .5f - .5f * b;
        s.slip = .1f * b;
        s.windUp = 3 * a;
        s.cockpit = (i / 840) & 1;
        s.pan = .8f * a;
        s.axial = b;
        s.azimuth = .4f * a;
        s.induced = 5 * s.power;
        s.range = 18 + 10 * a;
        s.clearance = 12 + 10 * b;
        s.water = (i / 360) & 1;
        s.glasses = (i / 660) & 1;
        s.echoes[0] = {.068f + .047f * b, .22f, a};
        s.echoes[1] = {.42f + .07f * a, .065f, -.8f};
        s.echoes[2] = {.17f - .04f * b, .13f, .8f};
        if (piston) {
            s.rpm = 2150 + 540 * a;
            s.speed = 48 + 20 * b;
            s.cockpit = 1;
            s.groundSpeed = s.speed;
            s.compression = {.04f + .02f * a, .03f + .02f * b, .02f};
        }
        auto before = Clock::now();
        sound.render(s, block.data(), frames);
        us[i] = std::chrono::duration<double, std::micro>(Clock::now() - before).count();
        sum += block[i % block.size()];
    }
    double elapsed = cpu() - start;
    std::sort(us.begin(), us.end());
    double ns = 1.e9 * elapsed / (passes * frames);
    std::printf("Sound · %.1f ns/frame · %.3f%% one core incl. timing · 256-frame block "
                "wall µs p50/99/99.9/max %.1f %.1f %.1f %.1f · budget %.1f µs · sum %.4f\n",
                ns, ns * Sound::rate / 1.e7, us[passes / 2], us[passes * 99 / 100],
                us[passes * 999 / 1000], us.back(), frames * 1.e6 / Sound::rate, sum);
    return !std::isfinite(sum);
}
