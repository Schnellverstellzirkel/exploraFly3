#include "airfield_survey.hpp"
#include "approach_track.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"
#include "timeline.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

int main(int argc, char **argv) try {
    auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
    AirfieldSurvey survey(raw);
    RoadNetwork road(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
    HeightMesh ground;
    ground.build(survey.wide(), survey.local(), 220.f, .075f, road.contacts());

    auto start = std::chrono::steady_clock::now();
    ApproachTrack track(argc > 1 ? argv[1] : "assets/kerrville.track");
    double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    double drift = 0., speedMin = 100, speedMax = 0., minZ = 100, maxSpin = 0;
    std::array<double, 3> lowest{1., 1., 1.};
    std::array<float, 3> last{};
    std::vector<double> travel;
    double bank{}, slip{}, peakLinear{}, peakAngular{}, peakJerk{};
    V3 previous{}, rates{}, acceleration{};
    constexpr int ticks = Timeline::hz / ApproachTrack::hz;
    for (int i = 0; i < track.length * Timeline::hz; ++i) {
        double seconds = i * Timeline::step;
        auto frame = track.sample(seconds);
        auto body = frame.body();
        auto reference = body.reference();
        drift = std::max({drift, length(body.cabinOrigin() - frame.cabin.centre),
                          length(reference.forward - frame.cabin.axes.forward),
                          length(reference.up - frame.cabin.axes.up),
                          length(reference.right - frame.cabin.axes.right)});
        for (unsigned j = 0; j < traveler::tyres.size(); ++j) {
            auto p = body.at(traveler::tyres[j]);
            double gap = p.z - ground.height(p.x, p.y);
            lowest[j] = std::min(lowest[j], gap);
            if ((gap < 0.) != (last[j] < 0.)) {
                std::printf("%.4f s  %s  wheel %u  %.3f m/s\n", seconds,
                            gap < 0. ? "load" : "release", j, length(frame.velocity));
            }
            last[j] = gap;
        }
        minZ = std::min(minZ, body.centre.z - ground.height(body.centre.x, body.centre.y));
        double speed = length(frame.velocity);
        speedMin = std::min(speedMin, speed);
        speedMax = std::max(speedMax, speed);
        maxSpin = std::max(maxSpin, length(frame.rates));
        auto velocity = body.axes.local(frame.velocity);
        bank = std::max(bank, std::abs(std::atan2(-body.axes.right.z, body.axes.up.z)));
        slip = std::max(slip, std::abs(std::atan2(velocity.x, velocity.y)));
        if (i) {
            auto a = (frame.velocity - previous) * Timeline::hz;
            auto alpha = (frame.rates - rates) * Timeline::hz;
            if (!std::isfinite(length(a) + length(alpha))) {
                throw std::runtime_error("Invalid motion derivative");
            }
            peakLinear = std::max(peakLinear, length(a));
            peakAngular = std::max(peakAngular, length(alpha));
            // Velocity is linear between exposures. Its derivative
            // changes at the keys, one exposure interval apart.
            if (i > 1 && i % ticks == 1) {
                peakJerk = std::max(peakJerk, length(a - acceleration) * ApproachTrack::hz);
            }
            acceleration = a;
        }
        previous = frame.velocity;
        rates = frame.rates;
        // Compare interval displacements with integrated velocities.
        constexpr double period = .3;
        if (i % ticks == 0 && seconds + period < track.length) {
            auto end = track.sample(seconds + period);
            auto delta = end.body().centre - body.centre;
            travel.push_back(length(delta - (frame.velocity + end.velocity) * (.5 * period)));
        }
    }
    std::sort(travel.begin(), travel.end());
    double p95 = travel[travel.size() * 95 / 100];
    std::printf(
        "Track %.3f ms, origin %.2f m, inverse drift %.3g, 300 ms displacement p95 %.2f mm\n"
        "Speed %.2f–%.2f m/s, peak rotation %.3f rad/s, centre minimum %.3f m\n"
        "Minimum tyre heights %.4f, %.4f, %.4f m\n",
        ms, survey.header.originElevation, drift, 1000 * p95, speedMin, speedMax, maxSpin, minZ,
        lowest[0], lowest[1], lowest[2]);
    std::printf(
        "Peak bank %.3f deg, kinematic sideslip %.3f deg, acceleration %.3f m/s², "
        "angular acceleration %.3f deg/s², inter-key jerk %.3f m/s³\n",
        deg(bank), deg(slip), peakLinear, deg(peakAngular), peakJerk);
    return drift > 1.e-10 || speedMin < 10 || speedMax > 60 || maxSpin > 1 || p95 > .08 ||
           *std::min_element(lowest.begin(), lowest.end()) < -.15;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
