// Record a half-second pass beside a cliff for the ordinary offline player.
// The starting pose and controls are common to both camera selections.
#include "chase.hpp"
#include "contact.cliff.ray.hpp"
#include "journey.hpp"
#include "survey.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace fly;

V3 portTip() {
    auto &h = contact::shell();
    V3 tip{};
    for (int i = 0; i < h.vertexCount; ++i) {
        auto p = h.vertices[i].position();
        if (p.x < tip.x) {
            tip = p;
        }
    }
    return tip;
}

void record(const Terrain &field, ContactSurface surface, Settings s, const std::string &file) {
    // A lateral scan at outcrop station 3 found a return on the
    // underside. Aim the flight along the neighbouring wall.
    auto roof = field.origin + V3{.5 * regionWidth + 1589.298748,
                                  .5 * regionWidth - 14537.690443, 920.6875};
    auto toward = orientation(rad(118.)).forward;
    auto forward = orientation(rad(210.)).forward;
    auto start = roof - toward * 8.1 - forward * 32.;
    auto tip = portTip();
    Journey trip(field, s);
    trip.surface = surface;
    trip.aircraft = launch(start, rad(210.), 0., 0., 125., trip.wind.sample(field, start, 0.));
    trip.stabilization = RigStabilizer(trip.aircraft.rates);
    trip.select(s.mount);
    trip.rig.rollOffset = s.mount == 4 ? chase::initial(trip.aircraft.pose.axes()) : 0.f;
    trip.look(rad(s.glasses ? -67. : -32.), rad(s.glasses ? 4. : 0.), 0.);
    trip.snapLook();
    trip.beginRecording();
    auto resets = trip.resets;
    double gap = 1.e6, far = 0., downward = 1.;
    int lips = 0;
    double clearance = 1.e6;
    int tick = 0;
    std::array<Camera, Timeline::hz / 2 + 1> cameras;
    for (int i = 0; i <= Timeline::hz / 2; ++i) {
        if (i) {
            trip.step({});
        }
        if (trip.resets != resets) {
            throw std::runtime_error("Unexpected impact on pass");
        }
        trip.sample(0.);
        cameras[i] = trip.scene.camera;
        auto &a = trip.aircraft;
        auto p = a.location - field.origin + a.pose * tip;
        auto ray = contact::cliff::probe(field, surface, p, p + 32. * toward, 0.);
        if (ray.end == 1.) {
            throw std::runtime_error("No wall beside aircraft");
        }
        gap = std::min(gap, 32. * ray.end);
        far = std::max(far, 32. * ray.end);
        downward = std::min(downward, ray.normal.z);
        lips += ray.normal.z < 0.;

        // A ray to the outermost vertex is an upper bound on the
        // translation needed to bring any part of the aircraft into
        // contact. Check the whole shell against this witness.
        auto displaced = a;
        double reach = 32. * ray.end + .01;
        displaced.location = a.location + toward * reach;
        auto hit = sweepTerrain(field, a, displaced, surface);
        if (!hit || hit.fraction == 0. || reach * hit.fraction > 32. * ray.end + .001) {
            throw std::runtime_error("Missed lateral translation");
        }
        if (reach * hit.fraction < clearance) {
            clearance = reach * hit.fraction;
            tick = i;
        }
    }
    std::printf("Port tip to wall %.3f to %.3f m, %d underside rays, minimum normal Z %.3f\n",
                gap, far, lips, downward);
    std::printf("Minimum lateral translation to impact %.3f m at tick %d\n", clearance, tick);
    trip.save(file.c_str());
    trip.log->verify();
    s.replay = file;
    Journey replay(field, s);
    replay.surface = surface;
    auto angle = [](V3 a, V3 b) { return std::atan2(length(cross(a, b)), dot(a, b)); };
    double shift = 0., turn = 0.;
    for (auto &live : cameras) {
        replay.sample(0.);
        auto &r = replay.scene.camera;
        shift = std::max(shift, length(live.eye - r.eye));
        turn = std::max({turn, angle(live.axes.forward, r.axes.forward),
                         angle(live.axes.up, r.axes.up)});
        if (!replay.finished()) {
            replay.step({});
        }
    }
    std::printf("Maximum replay lens error %.6g m, %.6g degrees\n", shift, turn / rad(1.));
    if (shift > .001 || turn > rad(.01)) {
        throw std::runtime_error("Replay camera drift");
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2) {
        throw std::invalid_argument("cliff-pass OUTPUT_PREFIX");
    }
    Settings s;
    s.size = {1920, 1080};
    s.single = true;
    s.route = 0;
    Terrain field;
    loadWorld(field, s);
    Survey cover;
    cover.read(field);
    cover.observed = readCrowns();
    ContactLakes guard;
    std::vector<Lake> lakes;
    resident::Runs runs;
    runs.find(field, lakes);
    guard.assign(field, runs.spans);
    joint::Charts charts;
    auto map = std::make_shared<joint::Exposure>();
    map->charts = &charts;
    if (!map->build(field, &cover, &guard)) {
        throw std::runtime_error("Missing cliff survey");
    }
    guard.cliffs = map;
    for (bool cockpit : {true, false}) {
        s.mount = cockpit ? 0 : 4;
        s.glasses = cockpit;
        record(field, {&guard}, s, std::string(argv[1]) + (cockpit ? "-f4.eft" : "-chase.eft"));
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
