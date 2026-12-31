#include "journey.hpp"
#include "eyewear.hpp"
#include <bit>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <unistd.h>

namespace {
using namespace fly;

struct Probe {
    Camera camera;
    double seconds, lever, rotor;
    float pan, phase;
    uint32_t route;
    double boost, ice;
    bool surge, agile;
};

bool same(double x, double y) {
    return std::bit_cast<uint64_t>(x) == std::bit_cast<uint64_t>(y);
}

bool same(V3 x, V3 y) {
    return same(x.x, y.x) && same(x.y, y.y) && same(x.z, y.z);
}

struct Result {
    long samples{}, labelMismatches{}, differences{};
    double angle{}, position{};

    void compare(const Probe &s, const Journey &j) {
        ++samples;
        labelMismatches += s.route != j.route;
        const auto &a = s.camera;
        const auto &b = j.scene.camera;
        const auto &x = a.axes;
        const auto &y = b.axes;
        double square =
            norm2(x.right - y.right) + norm2(x.forward - y.forward) + norm2(x.up - y.up);
        angle = std::max(angle, deg(2 * std::asin(std::min(1., std::sqrt(square / 8.)))));
        position = std::max(position, length(a.eye - b.eye));
        bool match = same(x.right, y.right) && same(x.forward, y.forward) && same(x.up, y.up) &&
                     same(a.eye.x, b.eye.x) && same(a.eye.y, b.eye.y) && same(a.eye.z, b.eye.z) &&
                     same(a.verticalFov, b.verticalFov) && same(a.nearPlane, b.nearPlane) &&
                     same(s.seconds, j.scene.time) && same(s.lever, j.shown.lever) &&
                     same(s.rotor, j.shown.rotorPhase) && same(s.pan, j.sound.pan) &&
                     same(s.phase, j.sound.phase) && same(s.boost, j.shown.boost) &&
                     same(s.ice, j.scene.weather.ice) && s.surge == j.command.surge &&
                     s.agile == j.command.agile;
        differences += !match;
    }
};

void run(const Terrain &field, Settings settings, bool dynamic, const char *keep = nullptr) {
    Journey live(field, settings);
    if (dynamic) {
        live.toggleGlasses();
        live.step({});
        live.look(rad(-82.), rad(-24.), 0.);
    }
    for (int i = 0; i < 48; ++i) {
        live.step({.12, .85, 0.});
    }
    live.sample(0.);
    double initial = deg(length(live.stabilization.correction()));
    live.beginRecording();
    int n = dynamic ? 2400 : 720;
    std::vector<Probe> frames;
    constexpr double offsets[]{0., .125, .8125};
    for (int i = 0; i <= n; ++i) {
        if (i) {
            if (dynamic && i == 933) {
                live.nextRoute();
            } else if (dynamic) {
                if (i % 307 == 173) {
                    live.toggleGlasses();
                }
                if (i == 63) {
                    live.recenter();
                }
                if (i == 127) {
                    live.look(rad(85.), rad(22.), 0.);
                }
                if (i == 523) {
                    live.snapLook();
                }
                if (i % 400 == 0) {
                    live.select((i / 400) % 6);
                }
                double t = i * Timeline::step;
                live.look(.001 * std::sin(t), .0003 * std::cos(.5 * t), i % 227 == 0 ? 1 : 0);
                live.scene.weather.ice = double(i % 257) / 256.;
                Pilot p{.02 * std::sin(.4 * t), .08 * std::cos(.7 * t), .04 * std::sin(t), .35};
                p.surge = (i % 600) < 370;
                p.agile = (i % 723) > 160;
                live.step(p);
            } else {
                live.step({});
            }
        }
        for (auto f : offsets) {
            if (i == n && f != 0.) {
                continue;
            }
            live.sample(f);
            frames.push_back({live.scene.camera, live.scene.time, live.shown.lever,
                              live.shown.rotorPhase, live.sound.pan, live.sound.phase, live.route,
                              live.shown.boost, live.scene.weather.ice, live.command.surge,
                              live.command.agile});
        }
    }
    std::string name = keep ? keep : ".cache/trace/journey-" + std::to_string(getpid()) + ".eft";
    live.save(name.c_str());
    settings.replay = name;
    Journey replay(field, settings);
    if (!keep) {
        std::remove(name.c_str());
    }
    if (!live.play()) {
        throw std::runtime_error("Cannot replay a completed in-memory recording");
    }
    Result r;
    size_t index = 0;
    for (int i = 0; i <= n; ++i) {
        if (i) {
            live.step({});
            replay.step({.35, -.6, 0.});
        }
        for (auto f : offsets) {
            if (i == n && f != 0.) {
                continue;
            }
            live.sample(f);
            replay.sample(f);
            r.compare(frames[index], live);
            r.compare(frames[index++], replay);
        }
    }
    std::printf("Journey · %s · start correction %.6f° · %ld samples · peak %.12g° / %.12g m · "
                "%ld camera/clock/lever/phase mismatches · %ld route label mismatches\n",
                dynamic ? "switches" : mounts[settings.mount].data(), initial, r.samples, r.angle,
                r.position, r.differences, r.labelMismatches);
    if (r.differences || r.labelMismatches || !live.finished() || !replay.finished()) {
        throw std::runtime_error("Journey replay mismatch");
    }
    if (dynamic) {
        Result seek;
        uint32_t rng = 278;
        for (unsigned i = 0; i < 2048; ++i) {
            rng = rng * 1664525u + 1013904223u;
            auto k = i == 0 ? uint32_t(n) : rng % uint32_t(n + 1);
            replay.seek(k);
            for (unsigned j = 0; j < std::size(offsets); ++j) {
                if (k == uint32_t(n) && j > 0) {
                    break;
                }
                replay.sample(offsets[j]);
                seek.compare(frames[k * std::size(offsets) + j], replay);
            }
        }
        std::printf("Journey · 2048 seeks · %ld samples · peak %.12g° / %.12g m · %ld "
                    "camera mismatches · %ld route label mismatches\n",
                    seek.samples, seek.angle, seek.position, seek.differences,
                    seek.labelMismatches);
        if (seek.differences || seek.labelMismatches) {
            throw std::runtime_error("Journey seek mismatch");
        }

        // Force glasses on for a clean external shot. Its direct angles
        // should receive the external rig effect without a new motor path.
        replay.playbackGlasses = true;
        int checked = 0;
        for (int i = 0; i < n; i += 17) {
            live.seek(i);
            if (live.rig.mount == 0 || live.scene.sensor.glasses) {
                continue;
            }
            live.sample(0.);
            replay.seek(i);
            replay.sample(0.);
            auto expected = live.scene.camera;
            eyewear::motion(expected, live.scene.aircraft, live.scene.time, live.rig.mount,
                             live.stabilization.filteredRates(), live.head);
            auto &seen = replay.scene.camera;
            if (!same(expected.axes.forward, seen.axes.forward) ||
                !same(expected.axes.up, seen.axes.up) || norm2(expected.eye - seen.eye)) {
                throw std::runtime_error("Glasses override changed a direct camera path");
            }
            ++checked;
        }
        if (!checked) {
            throw std::runtime_error("No direct camera shots in mixed replay");
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    std::filesystem::create_directories(".cache/trace");
    Terrain field;
    Settings settings;
    settings.single = true;
    loadWorld(field, settings);
    for (uint32_t m = 0; m < mounts.size(); ++m) {
        settings.mount = m;
        run(field, settings, false);
    }
    settings.mount = 0;
    run(field, settings, true, argc > 1 ? argv[1] : nullptr);
    return 0;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
