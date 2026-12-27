#include "journey.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

// Short scene with no bespoke camera or mixer. Record ordinary inputs for
// free look, under-power banking, a perspective cut and an acceleration.
int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("sound-pass OUTPUT.eft");
    }
    Settings settings;
    settings.route = 6;
    settings.mount = 0;
    settings.single = true;
    settings.glasses = true;
    settings.size = {1920, 1080};
    Terrain field;
    loadWorld(field, settings);
    Journey trip(field, settings);
    trip.look(0, 0, 3.8);
    for (int i = 0; i < Timeline::hz; ++i) {
        trip.step({});
    }
    trip.beginRecording();
    for (int i = 0; i < 16 * Timeline::hz; ++i) {
        double t = i * Timeline::step;
        auto move = [t](double a, double b, double c, double d) {
            return ramp(a, b, t) * (1 - ramp(c, d, t));
        };
        if (i == 8 * Timeline::hz) {
            trip.select(4);
        }
        if (i == 13 * Timeline::hz) {
            trip.select(0);
        }
        if (t < 8) {
            double pan = rad(75) * move(.55, 1.9, 2.4, 3.6) - rad(48) * move(5.2, 6.1, 6.45, 7.65);
            double tilt = rad(-6) * move(.55, 1.9, 2.4, 3.6);
            trip.look(pan - trip.rig.pan, tilt - trip.rig.tilt, 0);
        }
        Pilot input;
        input.boost = move(2.4, 3.3, 6.6, 7.2);
        input.roll = -.61 * move(3.2, 3.45, 4.0, 4.25) + .38 * move(5.2, 5.6, 6.3, 6.7);
        input.pitch = .25 * move(3.5, 4., 5.25, 5.65) + .26 * move(8., 8.35, 9.5, 10.05);
        input.level = t > 6.9 && t < 8.;
        input.surge = t > 9.6 && t < 11.95;
        input.agile = true;
        input.brake = .72 * move(13.45, 13.65, 14.2, 14.76);
        trip.step(input);
        if (i % Timeline::hz == 0) {
            trip.sample(0.);
            std::printf("%.0f  %.1f m/s  %.0f AGL  %.3f power  %d resets\n", t, trip.sound.speed,
                        trip.sound.clearance, trip.sound.power, trip.resets);
        }
    }
    trip.save(argv[1]);
    trip.log->verify();
    if (trip.resets != 1) {
        throw std::runtime_error("Unplanned flight reset");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
