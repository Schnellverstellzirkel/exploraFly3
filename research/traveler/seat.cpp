#include "airfield_survey.hpp"
#include "approach_track.hpp"
#include "read_pack.hpp"
#include "roadway.hpp"
#include "timeline.hpp"
#include "traveler.hpp"
#include "traveler_seat.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>

using namespace fly;
using namespace fly::traveler;

namespace {
#include "../../shaders/traveler.inc"

constexpr double dt = Timeline::step;
constexpr int stride = Timeline::hz / ApproachTrack::hz;
constexpr V3 rest{-.28830, -.23506, .65102}, half{.070, .075, .045};

void check(bool valid, const char *what) {
    if (!valid) {
        std::fprintf(stderr, "Traveler seat check failed at %s\n", what);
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

// Conservative separation of the entire permitted eye box and every
// cabin triangle. Include the full yoke, throttle and flap throws.
void clearance() {
    auto cabin = interior();
    auto d = datum();
    auto axis = unit(-d.forward + .115 * d.up);
    double nearest = 1e6;
    for (unsigned i = 0; i < cabin.indices.size(); i += 3) {
        V3 lo{1e6, 1e6, 1e6}, hi = -lo;
        for (unsigned j = i; j < i + 3; ++j) {
            const auto &v = cabin.vertices[cabin.indices[j]];
            V3 p = v.point.xyz();
            double radius = 0.;
            if (v.point.w >= Powder && v.normal.w == 1) {
                auto pivot = v.coordinates.xyz(), arm = p - pivot;
                p = pivot + axis * dot(arm, axis);
                radius = length(cross(arm, axis)) + .074;
            } else if (v.point.w >= Powder && v.normal.w == 2) {
                radius = .064;
            } else if (v.point.w == WingSkin && v.normal.w > 0) {
                radius = .518 * std::hypot(v.coordinates.z, v.coordinates.w);
            }
            p = d.local(p - shaft::hub) + north * ahead - rest;
            lo = {std::min(lo.x, p.x - radius), std::min(lo.y, p.y - radius),
                  std::min(lo.z, p.z - radius)};
            hi = {std::max(hi.x, p.x + radius), std::max(hi.y, p.y + radius),
                  std::max(hi.z, p.z + radius)};
        }
        auto gap = [](double a, double b, double h) { return std::max({a - h, -b - h, 0.}); };
        V3 g{gap(lo.x, hi.x, half.x), gap(lo.y, hi.y, half.y), gap(lo.z, hi.z, half.z)};
        nearest = std::min(nearest, length(g));
    }
    std::printf("Cabin clearance %.2f mm over %zu triangles\n", nearest * 1000.,
                cabin.indices.size() / 3);
    check(nearest > .09, "cabin clearance");
}

V3 rotation(const Axes &a, const Axes &b) {
    return .5 * (cross(a.right, b.right) + cross(a.forward, b.forward) + cross(a.up, b.up));
}

void inspect(const ApproachView &v, const Flight &f) {
    auto a = f.body().axes;
    V3 p = a.local(v.camera.eye - f.centre) - rest;
    check(std::abs(p.x) <= half.x && std::abs(p.y) <= half.y && std::abs(p.z) <= half.z &&
              dot(v.camera.axes.forward, a.forward) > .91 &&
              dot(v.camera.axes.up, a.up) > .91 && v.cabin.visible && v.cabin.cockpit,
          "eye envelope");
    check(v.phase == f.phase && v.radiansPerSecond == f.radiansPerSecond &&
              length(v.velocity - f.velocity) == 0. && length(v.rates - f.rates) == 0. &&
              v.aim.x == f.aim.x && v.aim.y == f.aim.y && v.aim.z == f.aim.z && v.aim.w == f.aim.w,
          "airframe channels");
}

struct State {
    Flight flight;
    Gear gear;
    Seat seat;

    void step(const Site &site, Pilot input = {}, double h = dt) {
        gear.step(flight, input, site, h);
        seat.step(flight, gear, h);
    }

    ApproachView view() const {
        auto v = seat.view(flight, .75);
        inspect(v, flight);
        return v;
    }
};

void acquire(const ApproachTrack &track, const Site &site) {
    double position{}, angle{}, sweep{}, dv{}, dw{}, first{}, turn{};
    std::vector<double> errors, angles;
    int count = 0, loaded = 0;
    for (int i = 0; i < stride * track.samples; ++i) {
        auto c = track.sample(i * dt);
        for (int sign : {1, -1}) {
            if ((!i && sign < 0) || (i >= (track.samples - 1) * stride && sign > 0)) {
                continue;
            }
            // The final seven ticks hold the eye but advance shaft phase.
            int j = std::min(i, (track.samples - 1) * stride) + sign;
            double delta = sign * dt;
            auto next = track.sample(j * dt);
            State state;
            state.flight.takeover(c, site.elevation);
            state.gear.takeover(state.flight, site);
            state.seat.takeover(c, next, delta);
            ++count;
            loaded += state.gear.grounded;
            auto v = state.view();
            position = std::max({position, length(c.camera.eye - v.camera.eye),
                                 length(c.cabin.centre - v.cabin.centre)});
            angle = std::max({angle, length(rotation(c.camera.axes, v.camera.axes)),
                              length(rotation(c.cabin.axes, v.cabin.axes))});
            sweep = std::max({sweep, std::abs(c.sweepX - v.sweepX), std::abs(c.sweepY - v.sweepY)});
            check(v.phase == c.phase && v.radiansPerSecond == c.radiansPerSecond &&
                      v.camera.verticalFov == c.camera.verticalFov &&
                      v.camera.nearPlane == c.camera.nearPlane && v.compensation == .75 &&
                      v.camera.offsetX == c.camera.offsetX && v.camera.offsetY == c.camera.offsetY,
                  "projection and phase");

            V3 velocity = (next.camera.eye - c.camera.eye) / delta;
            V3 spin = rotation(c.camera.axes, next.camera.axes) / delta;
            auto partial = state;
            constexpr double h = 1.e-6;
            partial.step(site, {}, h);
            auto u = partial.view();
            check(std::abs((u.phase - v.phase) / h - v.radiansPerSecond) < .001, "shaft speed");
            dv = std::max(dv, length((u.camera.eye - v.camera.eye) / h - velocity));
            dw = std::max(dw, length(rotation(v.camera.axes, u.camera.axes) / h - spin));
            state.step(site);
            auto a = state.view();
            first = std::max(first, length(a.camera.eye - v.camera.eye - velocity * dt));
            turn = std::max(turn, length(rotation(v.camera.axes, a.camera.axes) - spin * dt));
            if (sign > 0 && i % stride == 0) {
                for (int k = 1; k < stride; ++k) {
                    state.step(site);
                }
                auto live = state.view(), target = track.sample((i + stride) * dt);
                errors.push_back(length(live.camera.eye - target.camera.eye));
                angles.push_back(deg(length(rotation(live.camera.axes, target.camera.axes))));
                // Include the complete transition back to active gaze.
                for (int k = stride; k < Timeline::hz * 3 / 2; ++k) {
                    state.step(site);
                    state.view();
                }
            }
        }
    }
    auto p95 = [](auto &values) {
        std::sort(values.begin(), values.end());
        return values[values.size() * 95 / 100];
    };
    std::printf("%d cuts (%d loaded), max %.3g m %.3g rad %.3g rad sweep\n"
                "Derivative errors %.3g m/s %.3g rad/s. Tick %.4f mm %.4f deg. "
                "Next 30 Hz frame p95 %.2f mm %.3f deg\n",
                count, loaded, position, angle, sweep, dv, dw, first * 1000., deg(turn),
                p95(errors) * 1000., p95(angles));
    check(position < 1e-10 && angle < 1e-12 && sweep < 1e-12 && loaded > 0, "cut");
    check(dv < .0001 && dw < .0001 && first < .00020 && turn < rad(.025), "tangent");
    check(p95(errors) < .005 && p95(angles) < .12, "one exposure");

    // A caller can also supply two held samples with identical world
    // poses. The live eye should still keep moving with the aircraft.
    auto held = track.sample(track.length - dt);
    State tail;
    tail.flight.takeover(held, site.elevation);
    tail.gear.takeover(tail.flight, site);
    tail.seat.takeover(held, track.sample(track.length - 2. * dt), -dt);
    tail.step(site);
    check(length(tail.view().camera.eye - held.camera.eye - held.velocity * dt) < .002,
          "held tail");
}

void trace(const ApproachTrack &track, const Site &site) {
    auto emit = [](const ApproachView &v) {
        auto b = v.body();
        V3 p = b.axes.local(v.camera.eye - b.centre) * 1000.;
        auto &a = v.camera.axes;
        auto f = b.axes.local(a.forward);
        std::printf(" %.6f %.6f %.6f %.6f %.6f %.6f", p.x, p.y, p.z, deg(std::asin(f.z)),
                    deg(std::atan2(-dot(b.axes.up, a.right), dot(b.axes.up, a.up))),
                    deg(std::atan2(f.x, f.y)));
    };
    State trim;
    trim.flight.reset({0., 0., 500.}, 0., site.elevation);
    trim.gear.takeover(trim.flight, site);
    trim.seat.reset(trim.flight);
    for (int i = 0; i < track.samples; ++i) {
        emit(track.sample(double(i) / track.hz));
        emit(trim.view());
        std::puts("");
        for (int j = 0; j < stride; ++j) {
            trim.step(site);
        }
    }
}

void exercise(const ApproachTrack &track, const Site &site) {
    State trim;
    trim.flight.reset({0., 0., 500.}, .4, site.elevation);
    trim.gear.takeover(trim.flight, site);
    trim.seat.reset(trim.flight);
    for (int j = 0; j < 5; ++j) {
        State s = trim;
        if (j == 1 || j == 2) {
            auto c = track.sample(26.5);
            s.flight.takeover(c, site.elevation);
            s.gear.takeover(s.flight, site);
            s.seat.takeover(c, track.sample(26.5 + dt), dt);
        }
        Pilot command[] = {{}, {.brake = 1.}, {.boost = 1.},
                           {.roll = 1., .yaw = .6}, {.pitch = -1.}};
        for (int k = 0; k < 15 * Timeline::hz; ++k) {
            s.step(site, command[j]);
            auto v = s.view();
            if (s.gear.crashed) {
                s.step(site);
                auto next = s.view();
                check(length(v.camera.eye - next.camera.eye) == 0. &&
                          length(rotation(v.camera.axes, next.camera.axes)) == 0.,
                      "frozen impact");
                break;
            }
        }
        if (j < 3) {
            check(!s.gear.crashed && s.gear.grounded == (j == 1), "trim, stop and go-around");
        }
    }

    auto start = std::chrono::steady_clock::now();
    constexpr int ticks = 500000;
    double sum = 0.;
    for (int j = 0; j < ticks; ++j) {
        trim.flight.phase += dt * trim.flight.radiansPerSecond;
        trim.seat.step(trim.flight, trim.gear);
        auto v = trim.seat.view(trim.flight, .75);
        sum += v.camera.eye.z + v.camera.axes.forward.y + v.sweepX;
    }
    auto duration = std::chrono::duration<double>(std::chrono::steady_clock::now() - start);
    std::printf("Seat step and view %.1f ns (%.3f)\n", duration.count() * 1.e9 / ticks, sum);
}
} // namespace

int main(int argc, char **argv) {
    ApproachTrack track;
    Site site;
    if (argc > 1 && std::string_view(argv[1]) == "--trace") {
        trace(track, site);
        return 0;
    }
    clearance();
    acquire(track, site);
    exercise(track, site);
}
