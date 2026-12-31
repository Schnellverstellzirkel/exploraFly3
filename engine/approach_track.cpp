#include "approach_track.hpp"
#include "rotation.hpp"
#include "traveler_disk.hpp"
#include <fstream>
#include <stdexcept>

namespace fly {
ApproachTrack::ApproachTrack(const char *filename) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.read(reinterpret_cast<char *>(path.data()), sizeof(path)) || file.peek() != EOF) {
        throw std::runtime_error("Missing or incomplete Kerrville motion track");
    }
    for (const auto &key : path) {
        for (float c : key) {
            if (!std::isfinite(c) || std::abs(c) > 4096.f) {
                throw std::runtime_error("Invalid Kerrville motion track");
            }
        }
    }
    std::array<traveler::Body, samples> body;
    for (int i = 0; i < samples; ++i) {
        auto view = pose(double(i) / hz, 0.);
        body[i] = view.body();
    }
    // A quadratic fit about the centre of a 15-exposure window. The
    // shifted derivative at either end uses the same stencil. Express
    // the quadratic in orthogonal form j² - mean(j²).
    constexpr int half = 7;
    constexpr double mean = half * (half + 1) / 3.;
    constexpr double linear = (2 * half + 1) * mean;
    constexpr double quadratic = linear * ((3 * half * (half + 1) - 1) / 5. - mean);
    for (int i = 0; i < samples; ++i) {
        int c = std::clamp(i, half, samples - 1 - half);
        V3 velocity{}, spin{};
        const auto &b = body[i];
        for (int j = -half; j <= half; ++j) {
            double weight = hz * (j / linear + 2. * (i - c) * (j * j - mean) / quadratic);
            const auto &p = body[c + j];
            velocity += (p.centre - b.centre) * weight;
            auto rate = cross(b.axes.right, p.axes.right) + cross(b.axes.forward, p.axes.forward) +
                        cross(b.axes.up, p.axes.up);
            spin += rate * (.5 * weight);
        }
        motion[i] = {velocity, b.axes.local(spin)};
    }
}

ApproachView ApproachTrack::pose(double seconds, double compensation) const {
    // Hermite interpolation retains the registered 30 Hz poses exactly.
    // A 30 Hz sample cannot resolve whole revolutions. Restore the
    // missing turn here, so every refresh rate and lens sees one shaft.
    double time = std::clamp(seconds * hz, 0., samples - 1.);
    int i = std::min(int(time), samples - 2);
    double t = time - i;
    auto read = [&](unsigned channel) {
        double b = path[i][channel], c = path[i + 1][channel];
        double m = i ? .5 * (c - path[i - 1][channel]) : c - b;
        double n = i + 2 < samples ? .5 * (path[i + 2][channel] - b) : c - b;
        return b + t * (m + t * (3. * (c - b) - 2. * m - n + t * (m + n - 2. * (c - b))));
    };
    ApproachView out;
    out.compensation = compensation;
    auto axes = orientation(read(3), read(4), read(5));
    out.camera = {{read(0), read(1), read(2)}, axes, 2. * std::atan(540. / 1575.), .025};
    // Survey solves give the transform from the reference cabin to
    // the instantaneous eye, in right/down/forward coordinates.
    auto relative = spin({read(6), read(8), -read(7)}).axes();
    V3 offset = axes.world({read(9), read(11), -read(10)});
    out.cabin = {
        true,
        true,
        out.camera.eye + offset,
        {axes.world(relative.right), axes.world(relative.forward), axes.world(relative.up)}};
    out.phase = read(12) + 2. * pi * time;
    out.sweepX = read(13);
    out.sweepY = read(14);
    out.radiansPerSecond = read(15);
    if (seconds * hz > samples - 1.) {
        out.phase += (seconds - time / hz) * out.radiansPerSecond;
    }
    return out;
}

ApproachView ApproachTrack::sample(double seconds, double compensation) const {
    auto out = pose(seconds, compensation);
    double time = std::clamp(seconds * hz, 0., samples - 1.);
    int i = std::min(int(time), samples - 2);
    double t = time - i;
    out.velocity = motion[i].velocity * (1. - t) + motion[i + 1].velocity * t;
    out.rates = motion[i].rates * (1. - t) + motion[i + 1].rates * t;
    // The recording does not give control positions. Estimate the throttle
    // from quasi-steady disk torque at field density, and centre the yokes.
    auto axial = dot(out.body().axes.forward, out.velocity);
    auto load = traveler::diskLoad(out.radiansPerSecond, axial, 1.17);
    out.aim.z = float(std::clamp(load.torque / traveler::ratedTorque, 0., 1.));
    return out;
}
} // namespace fly
