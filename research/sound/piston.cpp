#include "airfield_survey.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"
#include "timeline.hpp"
#include "traveler_sound.hpp"
#include <cstdio>
#include <stdexcept>
#include <string_view>

using namespace fly;

// Produce unmodified float stereo at 48 kHz. Stationary cases change
// engine load independently of aspect. Flight queries real wheel gaps.
int main(int argc, char **argv) try {
    std::string_view mode = argc == 2 ? argv[1] : "";
    bool landing = mode == "flight" || mode == "offground";
    if (!landing && mode != "cockpit" && mode != "idle" && mode != "climb" && mode != "cut" &&
        mode != "pull" && mode != "turn") {
        throw std::invalid_argument("piston idle|cockpit|climb|cut|pull|turn|flight|offground");
    }
    ApproachTrack track;
    HeightMesh ground;
    double elevation = 479.52;
    if (landing) {
        auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
        AirfieldSurvey survey(raw);
        RoadNetwork road(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
        ground.build(survey.wide(), survey.local(), 220.f, .075f, road.contacts());
        elevation = survey.header.originElevation;
    }
    auto surface = [&](double x, double y) { return landing ? ground.height(x, y) : 0.; };
    constexpr int n = Sound::rate / Timeline::hz;
    static_assert(n * Timeline::hz == Sound::rate);
    Sound mix(Powerplant::traveler);
    float samples[2 * n];
    int duration = landing ? int(ApproachTrack::length) : 9;
    for (int tick = 0; tick < duration * Timeline::hz; ++tick) {
        double t = tick * Timeline::step;
        auto frame = track.sample(landing ? t : 4.);
        if (mode == "turn") {
            auto &a = frame.camera.axes;
            double p = rad(83.) * (ramp(1., 2., t) - 2 * ramp(3., 4., t) + ramp(6., 7., t));
            V3 r = a.right * std::cos(p) - a.forward * std::sin(p);
            a.forward = cross(a.up, r);
            a.right = r;
        }
        if (!landing) {
            double q = mode == "pull"    ? ramp(2, 4.5, t) * (1. - ramp(6., 7.8, t))
                       : mode == "climb" ? 1
                                         : 0;
            double rpm = mode == "idle" ? 640 : mode == "cut" ? 0 : 2020 + 630 * q;
            frame.radiansPerSecond = rpm * (pi / 30.);
            frame.velocity = frame.body().axes.forward * (mode == "idle" ? 0 : 43.2);
            frame.rates = {};
        }
        auto s = traveler::soundOf(frame, elevation, surface);
        if (mode == "offground") {
            s.compression = {};
        }
        mix.render(s, samples, n);
        if (std::fwrite(samples, sizeof(float) * 2, n, stdout) != n) {
            throw std::runtime_error("PCM output failed");
        }
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
