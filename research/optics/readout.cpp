// GPU probe against independent world-space point projections.
#include "buffer_dependency.hpp"
#include "camera_pipeline.hpp"
#include "recording_ray.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace fly;
struct Sample {
    F4 point, dimensions, prediction, shutter;
};

constexpr int count = 1024;
constexpr double exposure = .00031;

V3 limit(V3 value, double cap) {
    return value / std::sqrt(1. + norm2(value) / (cap * cap));
}

struct Pose {
    Camera camera;
    AirView body;
};

Pose pose(double t, int caseId, double fov) {
    Pose p;
    p.body.visible = true;
    p.camera.verticalFov = fov;
    if (caseId == 0) { // digital reframing
        p.camera.verticalFov *= t < 0 ? 1.06 : 1.;
    } else if (caseId == 1) { // fast pan
        p.camera.axes = orientation(rad(150.) * t, 0.);
    } else if (caseId == 2) { // lateral translation
        p.camera.eye = {2. * t, 0., -t};
    } else { // a turning aircraft and a moving eye
        p.body.centre = {120. * t, 18. * t, 800.};
        p.body.axes = orientation(.1 * t, .2 * t, -.9 * t);
        p.camera.eye = p.body.centre + p.body.axes.world({.1 * t, .2, 1.5 - .04 * t});
        p.camera.axes = orientation(-.82 * t, .65 * t, -1.2 * t);
        p.camera.verticalFov *= t < 0 ? .94 : 1.;
    }
    return p;
}

struct Error {
    double mv{}, visible{}, row{}, radius{}, zoom{}, pan{}, oldPan{}, oldZoom{};
    void compare(const Sample &sample, int caseId, double hz, const Pose &now, const Pose &old) {
        const auto size = sample.dimensions;
        const double depth = sample.point.z;
        V3 expectedMv{}, expectedRow{}, expectedRadius{};
        if (caseId != 4 && depth && depth > -65500.) {
            const double x = sample.point.x - .5 * size.x;
            const double y = sample.point.y - .5 * size.y;
            const double f = .5 * size.y / std::tan(now.camera.verticalFov * .5);
            const double previousF = .5 * size.y / std::tan(old.camera.verticalFov * .5);
            const double inv = depth > 64960. ? 0. : 1. / std::abs(depth);
            V3 ray = now.camera.axes.world({x / f, 1., -y / f});
            V3 relative = ray + (now.camera.eye - old.camera.eye) * inv;
            if (depth < 0.) {
                auto attached = now.body.axes.local(ray + (now.camera.eye - now.body.centre) * inv);
                relative = old.body.axes.world(attached) + (old.body.centre - old.camera.eye) * inv;
            }
            const auto view = old.camera.axes.local(relative);
            const auto fixed = old.camera.axes.local(ray);
            auto pixels = [&](double u, double v) {
                return V3{u * size.z / size.x, v * size.w / size.y, 0.};
            };
            auto derivative = [&](V3 p) {
                return pixels(f * p.x - x * p.y, -f * p.z - y * p.y);
            };
            if (view.y > .01) {
                expectedMv = pixels(previousF * view.x / view.y - x, -previousF * view.z / view.y - y);
            }
            double scan = x / std::sqrt(f * f + 2. * (x * x + y * y) / 3.);
            V3 rolling = (derivative(view) - derivative(fixed)) * (scan * Sensor::scanSeconds * hz);
            expectedRow = limit(rolling, 5. * size.w / 1080.);
            expectedRadius = limit(derivative(view) * (.5 * exposure * hz), 4. * size.w / 1080.);
            if (caseId == 1 && size.w == 1080) {
                // Independent analytic time derivative of an instantaneous yaw.
                const V3 exact = limit(pixels(f + x * x / f, x * y / f) * (.5 * exposure * rad(150.)),
                                       4. * size.w / 1080.);
                pan = std::max(pan, length(exact - sample.shutter.xyz()));
                V3 legacy = limit(expectedMv * (.5 * exposure * hz), 4.);
                oldPan = std::max(oldPan, length(exact - legacy));
            }
        }
        auto p = sample.prediction;
        auto measuredMv = V3{p.x, p.y, 0.}, measuredRow = V3{p.z, p.w, 0.};
        if (!std::isfinite(norm2(measuredMv) + norm2(measuredRow) + norm2(sample.shutter.xyz()))) {
            throw std::runtime_error("Nonfinite camera motion");
        }
        double x = sample.point.x * size.z / size.x + expectedMv.x;
        double y = sample.point.y * size.w / size.y + expectedMv.y;
        mv = std::max(mv, length(expectedMv - measuredMv));
        if (x >= 0. && x < size.z && y >= 0. && y < size.w) {
            visible = std::max(visible, length(expectedMv - measuredMv));
        }
        row = std::max(row, length(expectedRow - measuredRow));
        radius = std::max(radius, length(expectedRadius - sample.shutter.xyz()));
        if (caseId == 0) {
            zoom = std::max({zoom, length(measuredRow), length(sample.shutter.xyz())});
            oldZoom = std::max(oldZoom, length(limit(expectedMv * (.5 * exposure * hz), 4.)));
        }
    }
};
} // namespace

int main() try {
    using namespace fly;
    Gpu gpu;
    gpu.open();
    Buffer samples;
    samples.create(gpu, count * sizeof(Sample), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto *data = static_cast<Sample *>(samples.ptr);
    Pass probe;
    probe.compute(gpu, "readout.comp", {storage(samples)}, sizeof(ResolveFrame));
    Error error;
    int checked = 0;
    for (auto extent : {VkExtent2D{1920, 1080}, VkExtent2D{961, 541}, VkExtent2D{3440, 1440},
                        VkExtent2D{3840, 2160}}) {
        auto output = CameraPipeline::captureExtent(extent);
        for (int i = 0; i < count; ++i) {
            constexpr float depths[]{.7f, -1.f, -5.f, 250.f, 2000.f, 65504.f, 0.f, -65504.f};
            data[i] = {{.5f + float((i * 193) % extent.width),
                        .5f + float((i * 73) % extent.height), depths[i % 8]},
                       {float(extent.width), float(extent.height), float(output.width),
                        float(output.height)}};
        }
        for (double hfov : {124., 63., 4.}) {
            double vfov = actionFov(double(extent.width) / extent.height, rad(hfov));
            for (double hz : {30., 60., 240.}) {
                for (int k = 0; k < 5; ++k) {
                    auto now = pose(0., k, vfov), old = pose(-1. / hz, k, vfov);
                    Sampling sampling;
                    sampling.advance(extent, old.camera, old.body, {}, 0.);
                    if (k == 4) {
                        sampling.reset();
                    }
                    sampling.advance(extent, now.camera, now.body, {}, 1. / hz);
                    if (sampling.cut() != (k == 4)) {
                        throw std::runtime_error("Unexpected cut");
                    }
                    auto frame = sampling.data;
                    float height = sampling.cut() ? 0.f : sampling.sensorHeight();
                    frame.filter = {1.f, 1.f, height, 1.f};
                    frame.sensor = {0.f, float(hz * exposure), float(hz * Sensor::scanSeconds)};
                    if (!sampling.cut()) {
                        prepareRecordingMotion(frame, extent);
                    }
                    auto cmd = gpu.begin();
                    probe.bind(cmd, 0, &frame);
                    vkCmdDispatch(cmd, count / 64, 1, 1);
                    bufferDependency(cmd, samples, 0, samples.size,
                                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
                                     VK_PIPELINE_STAGE_2_HOST_BIT, VK_ACCESS_2_HOST_READ_BIT);
                    gpu.finish(cmd);
                    for (int i = 0; i < count; ++i) {
                        error.compare(data[i], k, hz, now, old);
                    }
                    checked += count;
                }
            }
        }
    }
    std::printf("%d probes, worst px prediction %.6f (visible %.6f), scan %.6f, radius %.6f\n",
                checked, error.mv, error.visible, error.row, error.radius);
    std::printf("Zoom artefact %.6f -> %.6f px, yaw error %.6f -> %.6f px\n", error.oldZoom,
                error.zoom, error.oldPan, error.pan);
    // Off-screen predictions extend far beyond the lens, even at 4 degrees.
    // The encoder rounds accepted vectors to quarter pixels. Separately test
    // the finite-step approximation against instantaneous angular velocity.
    bool accurate = error.visible < .01 && error.row < .002 && error.radius < .002;
    bool improved = error.pan < .1 * error.oldPan && error.zoom < .001;
    return accurate && improved ? 0 : 1;
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
