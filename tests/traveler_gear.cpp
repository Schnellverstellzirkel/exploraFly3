#include "airfield_survey.hpp"
#include "approach_track.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"
#include "timeline.hpp"
#include "traveler_gear.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace fly;
using traveler::Flight;
using traveler::Gear;

namespace {
constexpr int hz = Timeline::hz;
constexpr double dt = Timeline::step;

void check(bool valid, const char *what) {
    if (!valid) {
        std::fprintf(stderr, "Traveler gear check failed at %s\n", what);
        std::exit(1);
    }
}

// CPU equivalent of Approach::surface on the game's terrain and road packs.
struct Site {
    HeightMesh ground;
    std::vector<RoadSpan> decks;
    double elevation;

    Site() {
        auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
        AirfieldSurvey survey(raw);
        RoadNetwork roads(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
        ground.build(survey.wide(), survey.local(), 220.f, .075f, roads.contacts());
        decks = std::move(roads.decks);
        elevation = survey.header.originElevation;
    }

    double surface(double x, double y) const {
        double z = ground.height(x, y);
        for (auto &deck : decks) {
            z = deck.elevation(x, y, z);
        }
        return z;
    }
};

struct Flat {
    double surface(double, double) const { return 0.; }
};

double travelError(const Flight &f, const Gear &g, const auto &site) {
    double error = 0.;
    for (unsigned j = 0; j < traveler::tyres.size(); ++j) {
        auto p = f.body().at(traveler::tyres[j]);
        double d = std::max(0., site.surface(p.x, p.y) - p.z);
        error = std::max(error, std::abs(d - g.compression[j]));
    }
    return error;
}

void replay(const Site &site) {
    ApproachTrack track;
    int loaded = 0, rejected = 0, stops = 0;
    double dx{}, da{}, error{}, peak{}, sink{}, low = 1e6, high{}, clearance = 1e6;
    std::vector<double> position, bearing;
    auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < int(track.length * hz); ++i) {
        auto view = track.sample(i * dt);
        Flight initial;
        initial.takeover(view, site.elevation);
        Gear gear;
        gear.takeover(initial, site);
        check(length(initial.centre - view.body().centre) < 1e-10 &&
                  length(initial.velocity - view.velocity) == 0. &&
                  length(initial.rates - view.rates) == 0. && initial.phase == view.phase &&
                  initial.radiansPerSecond == view.radiansPerSecond &&
                  travelError(initial, gear, site) < 1e-10,
              "takeover");

        Flight f = initial;
        Gear g = gear;
        g.step(f, {}, site);
        V3 turn = (initial.orientation.inverse() * f.orientation).vector();
        dx = std::max(dx, length((f.centre - initial.centre) - initial.velocity * dt));
        da = std::max(da, length(turn - dt * initial.rates));
        check(!g.crashed && dx < .0001 && da < .0001, "first tick");
        if (i % (hz / track.hz) != 0) {
            continue;
        }
        loaded += gear.grounded;
        for (int j = 1; j < 3 * hz; ++j) {
            g.step(f, {}, site);
            peak = std::max(peak, f.load);
            check(!g.crashed && length(f.acceleration) < 20. && f.load > .45, "neutral handoff");
            if (gear.grounded && j + 1 == hz / track.hz) {
                auto end = track.sample(i * dt + 1. / track.hz).body();
                position.push_back(length(f.centre - end.centre));
                bearing.push_back(length(f.body().axes.forward - end.axes.forward));
            }
        }

        // A sustained dive into the terrain must stop at a valid pose.
        f = initial;
        g = gear;
        for (int j = 0; j < 10 * hz; ++j) {
            auto p = f.centre;
            double phase = f.phase;
            g.step(f, {.pitch = -1.}, site);
            if (g.crashed) {
                ++rejected;
                g.step(f, {.boost = 1.}, site);
                check(g.crashed && phase == f.phase && length(f.centre - p) == 0., "crash latch");
                break;
            }
        }

        // Repeat the final 140 frames with brakes and with power.
        if (i < (track.samples - 140) * (hz / track.hz)) {
            continue;
        }
        f = initial;
        g = gear;
        bool touched = false, stopped = false;
        Point first{};
        for (int j = 0; j < 14 * hz; ++j) {
            g.step(f, {.brake = 1.}, site);
            check(!g.crashed && f.load < 3. && length(f.acceleration) < 20., "braking stability");
            if (!touched && g.grounded) {
                first = f.centre;
                touched = true;
            }
            if (!stopped && length(f.velocity) < .15) {
                double d = length(f.centre - first);
                low = std::min(low, d);
                high = std::max(high, d);
                stopped = true;
                ++stops;
            }
            if (g.grounded && j % 8 == 0) {
                error = std::max(error, travelError(f, g, site));
            }
            sink = std::max(sink, g.landingSpeed);
        }
        check(stopped && touched && g.grounded && length(f.velocity) < .01, "rollout stop");
        f = initial;
        g = gear;
        for (int j = 0; j < 11 * hz; ++j) {
            g.step(f, {.boost = 1.}, site);
        }
        double height = f.centre.z - site.surface(f.centre.x, f.centre.y);
        clearance = std::min(clearance, height);
        check(!g.crashed && !g.grounded && height > 10. && f.velocity.z > 1., "go-around");
    }
    check(loaded > 0 && rejected > 500 && rejected < track.samples, "coverage");
    check(error < .001 && low > 90. && high < 210., "metered braking");
    auto p95 = [](std::vector<double> &v) {
        std::sort(v.begin(), v.end());
        return v[v.size() * 95 / 100];
    };
    double metres = p95(position), degrees = deg(p95(bearing));
    check(metres < .01 && degrees < .20, "next frame after loaded handoff");
    std::printf("Loaded starts vs next recorded frame, p95 %.2f mm and %.3f deg\n",
                1000. * metres, degrees);
    std::printf("%d loaded starts. First step %.1f um, %.1f urad. Peak %.2f g. %d rejected dives. "
                "%d stops in %.1f to %.1f m, peak sink %.2f m/s, tyre error %.1f um. "
                "Minimum go-around height %.2f m. Replay suite %.2f s\n",
                loaded, dx * 1e6, da * 1e6, peak, rejected, stops, low, high, sink, error * 1e6,
                clearance, std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
                               .count());
}

void touchAndGo(const Site &site) {
    ApproachTrack track;
    Flight f;
    Gear g;
    f.takeover(track.sample(28.2), site.elevation);
    g.takeover(f, site);
    check(g.grounded && g.rimSpeed[0] > 20. && g.rimSpeed[1] > 20., "loaded wheel spin");
    for (int j = 0; j < 3 * hz; ++j) {
        g.step(f, {.brake = 1.}, site);
    }
    check(g.grounded && length(f.velocity) < 23., "initial deceleration");
    for (int j = 0; j < 16 * hz; ++j) {
        g.step(f, {.boost = 1.}, site);
    }
    check(!g.crashed && !g.grounded && f.velocity.z > 2., "power after braking");
}

void decks(const Site &site) {
    double drift{};
    check(!site.decks.empty(), "road data");
    for (auto d : site.decks) {
        double heading = std::atan2(d.u, d.v);
        Flight f;
        Gear g;
        f.reset({d.x, d.y, d.z + 1.09}, heading, site.elevation, 32.);
        f.orientation = attitude(heading, rad(2.));
        f.velocity = {};
        f.radiansPerSecond = 650. * pi / 30.;
        g.takeover(f, site);
        Point rest{};
        for (int j = 0; j <= 40 * hz; ++j) {
            g.step(f, {.brake = 1.}, site);
            check(!g.crashed && g.grounded, "deck support");
            if (j == 5 * hz) {
                rest = f.centre;
            }
            if (j >= 5 * hz) {
                drift = std::max(drift, length(f.centre - rest));
            }
        }
        check(std::abs(f.load - 1.) < .01 && drift < .001, "parked aircraft");
    }
    std::printf("%zu surveyed decks, max 35 s parking drift %.3f mm\n", site.decks.size(),
                drift * 1e3);
}

void airfield() {
    Flat site;
    for (auto mode : {0, 1, 2}) {
        // Gross-weight level strip. Let the engine settle with a stationary
        // body, or a prescribed 58 mph flow for the landing case.
        bool landing = mode == 2;
        double speed = landing ? 58. * .44704 : 0.;
        Flight f;
        Gear g;
        f.reset({}, 0., 0., 32., 2200. * .45359237);
        f.flapTarget = landing;
        for (int j = 0; j < 8 * hz; ++j) {
            f.centre = {};
            f.orientation = {};
            f.velocity = north * speed;
            f.rates = {};
            f.step({.brake = 1.});
        }
        f.centre = {0., 0., landing ? 1.149 : 1.09};
        f.orientation = attitude(0., rad(landing ? 6. : 2.));
        f.velocity = {0., speed, landing ? -.2 : 0.};
        f.rates = {};
        g.takeover(f, site);
        double abort = 0.;
        for (int j = 0; j < 30 * hz; ++j) {
            if (mode == 1 && !abort && length(f.velocity) > 21.) {
                abort = f.centre.y;
            }
            Pilot p;
            p.brake = landing || abort;
            p.boost = !p.brake;
            p.pitch = mode == 0 && length(f.velocity) > 25.5 ? .33 : 0.;
            g.step(f, p, site);
            check(!g.crashed && f.load < 2., "level strip");
            if (mode == 0 && !g.grounded && f.centre.z > 1.17) {
                break;
            }
            if (p.brake && length(f.velocity) < .15) {
                break;
            }
        }
        double distance = f.centre.y - abort;
        if (mode == 0) {
            check(!g.grounded && std::abs(distance / .3048 - 880.) < 80., "takeoff");
        } else {
            check(g.grounded && length(f.velocity) < .15, "braked stop");
            check(landing ? std::abs(distance / .3048 - 380.) < 45. : abort && distance < 110.,
                  "landing or abort");
        }
        std::printf("%s %.1f m / %.0f ft\n", landing ? "Landing" : abort ? "Abort" : "Takeoff",
                    distance, distance / .3048);
    }
}

void steering() {
    Flat site;
    for (double hand : {-1., 1.}) {
        Flight f;
        Gear g;
        f.reset({0., 0., 1.09}, 0., 0., 32.);
        f.orientation = attitude(0., rad(2.));
        f.velocity = {};
        f.radiansPerSecond = 650. * pi / 30.;
        g.takeover(f, site);
        for (int j = 0; j < 4 * hz; ++j) {
            double pedal = j > 2 * hz ? hand : 0.;
            g.step(f, {.yaw = pedal, .boost = 1.}, site);
        }
        check(g.grounded && !g.crashed && hand * f.body().axes.forward.x > .2 &&
                  hand * g.steering > .05 && hand * (g.rimSpeed[0] - g.rimSpeed[1]) > .5,
              "caster and differential brakes");
    }
}

void strikes() {
    Flat site;
    for (V3 test : {V3{1.6, 0., 25.}, V3{1.6, 0., -25.}, V3{1.5, 22., 0.},
                    V3{1.53, -21., 0.}, V3{1.24, 0., 0.}}) {
        Flight f;
        f.reset({0., 0., test.x}, 0., 0.);
        f.orientation = attitude(0., rad(test.y), rad(test.z));
        f.velocity = {0., 20., -5.};
        Gear g;
        g.takeover(f, site);
        for (int i = 0; i < hz / 4; ++i) {
            g.step(f, {}, site);
        }
        check(g.crashed && g.landingSpeed > 3., "structural strike or excessive sink rate");
        g.reset();
        check(!g.crashed && !g.grounded, "restart");
    }
}
} // namespace

int main() {
    Site site;
    strikes();
    airfield();
    steering();
    decks(site);
    touchAndGo(site);
    replay(site);
}
