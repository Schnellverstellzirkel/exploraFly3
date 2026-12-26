#include "journey.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;

double difference(Axes r, Axes t) {
    // Relative angle from the Frobenius norm is accurate near equality.
    double square = norm2(r.right - t.right) + norm2(r.forward - t.forward) + norm2(r.up - t.up);
    return 2 * std::asin(std::min(1., std::sqrt(square * .125)));
}

void run(const Terrain &field, Settings options, int warmup) {
    Journey live(field, options);
    for (int i = 0; i < warmup; ++i) {
        live.step({.12, .85, 0.});
    }
    live.sample(0.);
    Camera before = live.scene.camera;
    live.beginRecording();
    std::array<Camera, 721> samples, predictions;
    for (int i = 0; i < int(samples.size()); ++i) {
        live.sample(0.);
        samples[i] = live.scene.camera;
        if (i + 1 < int(samples.size())) {
            live.sample(.8125);
            predictions[i] = live.scene.camera;
            if (i == 252 || i == 361 || i == 552 || i == 645) {
                live.select((live.rig.mount + 1) % 4);
            }
            live.look(.009 * std::cos(i * .018), .006 * std::sin(i * .038), i == 119 ? .5 : 0.);
            if (i == 417) {
                live.launchAt(options.route);
            } else {
                Pilot command;
                if (i >= 247) {
                    command.roll = .7 * std::sin(i * .045);
                    command.pitch = .18 * std::sin(i * .021);
                }
                live.step(command);
            }
        }
    }
    const char *path = ".cache/rhythm/continuity.eft";
    live.save(path);
    options.replay = path;
    Journey replay(field, options);
    double maxError = 0, maxRepeat = 0, maxPrediction = 0, maxEye = 0.;
    auto compare = [&](const Camera &a, const Camera &b) {
        maxEye = std::max(maxEye, length(a.eye - b.eye));
        if (a.verticalFov != b.verticalFov || a.nearPlane != b.nearPlane) {
            throw std::runtime_error("replay lens mismatch");
        }
        return deg(difference(a.axes, b.axes));
    };
    for (int i = 0; i < int(samples.size()); ++i) {
        replay.sample(0.);
        Camera pose = replay.scene.camera;
        double error = compare(samples[i], pose);
        if (i == 0 || i == 24 || i == 60 || i == 120 || i == 240 || i == 480 || i == 720) {
            std::printf("t=%5.3f s replay error %.8f deg\n", i * Timeline::step, error);
        }
        maxError = std::max(maxError, error);
        replay.sample(.8125);
        if (i + 1 < int(samples.size())) {
            double predicted = compare(predictions[i], replay.scene.camera);
            maxPrediction = std::max(maxPrediction, predicted);
        }
        replay.sample(0.);
        maxRepeat = std::max(maxRepeat, compare(pose, replay.scene.camera));
        if (!replay.finished()) {
            replay.step({});
        }
    }
    double cut = compare(before, samples[0]);
    std::printf("warmup %d, recording jump %.8f deg, replay max %.8f deg, fractional max %.8f deg, "
                "repeat max %.8f deg, eye max %.12g m\n",
                warmup, cut, maxError, maxPrediction, maxRepeat, maxEye);
    if (std::max({maxError, maxPrediction, maxRepeat, cut}) > 1e-10 || maxEye > 1e-10) {
        throw std::runtime_error("camera discontinuity");
    }
}
} // namespace

int main() {
    using namespace fly;
    Settings s;
    s.route = 0;
    s.single = true;
    s.mount = 0;
    Terrain field;
    loadWorld(field, s);
    run(field, s, 0);
    run(field, s, 48);
}
