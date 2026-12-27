#include "flight.hpp"
#include "sound.hpp"
#include "mount.hpp"
#include "eyewear.hpp"
#include "timeline.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string_view>

using namespace fly;

// A repeatable array of conditions plus an actual 240 Hz manoeuvre. Write
// floating stereo to stdout. No SDL output device and no microphone input.
int main(int argc, char **argv) try {
    const bool extended = argc == 3 && std::string_view(argv[2]) == "--long";
    if (argc != 2 && !extended) {
        throw std::invalid_argument(
            "listen cockpit|fin|bank|speed|brake|cut|flight|quiet|pull|orbit|turn|cuts [--long]");
    }
    const std::string_view mode = argv[1];
    constexpr int n = Sound::rate / Timeline::hz;
    static_assert(n * Timeline::hz == Sound::rate);
    Sound mix;
    float samples[2 * n];
    Airframe a = launch({0., 0., 1300.}, 0.);
    bool motion = mode == "flight";
    bool cockpit = mode == "cockpit" || mode == "quiet" || motion || mode == "pull" ||
                   mode == "turn" || mode == "cuts";
    bool orbit = mode == "orbit";
    if (!cockpit && !orbit && mode != "fin" && mode != "bank" && mode != "speed" &&
        mode != "brake" && mode != "cut") {
        throw std::invalid_argument("Unknown listening condition");
    }
    const bool study = orbit || mode == "pull" || mode == "turn";
    const int duration = motion ? 14 : study ? 9 : (extended ? 19 : 4);
    for (int tick = 0; tick < duration * Timeline::hz; ++tick) {
        double t = tick * Timeline::step;
        Pilot input;
        if (motion) {
            input.surge = t >= 3. && t < 6.4;
            input.agile = true;
            input.roll = .45 * ramp(6.6, 6.8, t) * (1. - ramp(7.5, 7.8, t));
            input.pitch = .39 * ramp(6.9, 7.2, t) * (1. - ramp(8., 8.3, t));
            input.level = t >= 8.4;
            input.brake = .8 * ramp(9.4, 9.7, t) * (1. - ramp(10.3, 10.6, t));
            V3 gust = {2.2 * std::sin(1.43 * t), .83 * std::cos(.4 * t), .7 * std::sin(2.2 * t)};
            integrate(a, input, gust, Timeline::step);
        }
        AirView craft;
        craft.centre = a.location;
        craft.axes = a.pose.axes();
        Camera camera =
            cockpit ? eyewear::view(craft, rad(68)) : mount(Mount::fin).camera(craft, rad(49));
        if (orbit) {
            double phi = 2. * pi * t / duration;
            auto bearing = V3{std::sin(phi), -std::cos(phi), .17};
            camera.eye = craft.centre + 18. * unit(bearing);
            camera.axes.forward = -unit(bearing);
            camera.axes.right = unit(cross(camera.axes.forward, zenith));
            camera.axes.up = cross(camera.axes.right, camera.axes.forward);
        }
        if (mode == "turn") {
            // Centre, right, left, then behind. Keep the aircraft fixed.
            double pan = rad(83.) * (ramp(1., 2., t) - 2 * ramp(3., 4.1, t) + 3 * ramp(5., 6.8, t) -
                                     2 * ramp(7.5, 8.6, t));
            camera = eyewear::view(craft, rad(68), pan);
        }
        if (mode == "cuts") {
            cockpit = int(t * 2) % 2 == 0;
            camera = cockpit
                         ? eyewear::view(craft, rad(68))
                         : mount(int(t) % 2 ? Mount::starboard : Mount::fin).camera(craft, rad(52));
        }
        auto s = soundOf(a, camera, cockpit, mode == "quiet" ? 12. : 1100., mode == "quiet");
        if (mode == "pull") {
            // Fixed speed and aspect. Isolate engine load from the rest of the aircraft.
            s.power = .16f + .84f * float(ramp(2., 3.8, t) * (1. - ramp(5.5, 6.6, t)));
            s.rpm = float(Python::rpm(s.power));
            s.induced = float(Python(s.speed, s.density).induced(s.power));
        }
        if (mode == "bank") {
            s.roll = 1.8f;
            s.load = 2.7f;
            s.slip = .055f;
        }
        if (mode == "brake") {
            s.brake = 1.f;
        }
        if (mode == "speed") {
            s.speed = 3.f * s.soundSpeed;
            s.rpm = 1230.77f;
            s.power = 1.f;
        }
        if (mode == "cut") {
            s.rpm = 0;
            s.power = 0;
            s.induced = 0;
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
