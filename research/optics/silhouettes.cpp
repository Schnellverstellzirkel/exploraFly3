// Isolate rolling readout at rigid silhouettes in the game camera.
// The HDR chart is the scene at the middle of the exposure. Vary only
// the previous camera and airframe. See silhouettes.md.
#include "camera_pipeline.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
using namespace fly;
constexpr VkExtent2D size{1920, 1080};
constexpr int count = 1920 * 1080;
constexpr float ranges[]{.185f, .48f, .97f, 2.f, .48f, .48f, .48f, .48f};

struct Pose {
    Camera eye;
    AirView body;
};

Pose pose(double t, int mode, int rate, double focal) {
    Pose p{};
    double angle = rad(rate * 10.) * t;
    p.body.visible = true;
    p.body.centre = {24. * t, 11. * t, 4.};
    p.body.axes = orientation(mode <= 1 ? angle : 0.);
    p.eye.eye = p.body.centre + V3{mode == 3 ? .6 * angle : 0., 0., 0.};
    p.eye.axes = orientation(mode == 0 || mode == 2 ? angle : 0.);
    p.eye.verticalFov = 2. * std::atan(540. / focal);
    return p;
}

// Project a point on the moving occluder independently of the shader.
// At centre time both bases are the identity and the eye is at the
// aircraft origin. The wide lens stabilizes rotation at infinity.
double shift(const Pose &old, bool wide, double f, int x, int y, double z) {
    V3 ray = {(x - 960.) / f, 1., -(y - 540.) / f};
    auto p = old.body.axes.world(ray) + (old.body.centre - old.eye.eye) / z;
    auto v = old.eye.axes.local(p);
    auto m = v / v.y - ray;
    if (wide) {
        m = v - old.eye.axes.local(ray);
        m = m - ray * m.y;
    }
    double scan = ray.x / std::sqrt((1. + 2. * norm2(ray)) / 3.);
    if (!wide) {
        double r = std::hypot(ray.x, ray.z);
        if (r > 0.)
            scan = (ray.x / r) * (2. * std::sin(.5 * std::atan(r)));
    }
    auto delta = m * (-f * scan * Sensor::scanSeconds * 30.);
    return delta.x / std::sqrt(1. + norm2(delta) / 25.);
}

struct Profile {
    double centre{}, contrast{};
};

Profile measure(const uint8_t *image, int x, int y, int side, bool rod) {
    std::array<double, 36> row{};
    for (int i = 0; i < 36; ++i) {
        int u = x + (side > 0 ? i - 18 : 17 - i);
        for (int j = y - 16; j < y + 16; ++j) {
            auto p = image + 4 * (j * 1920 + u);
            row[i] += (.2126 * p[0] + .7152 * p[1] + .0722 * p[2]) / 32.;
        }
    }
    double sky = 0., edge = 0.;
    for (int i = 3; i < 9; ++i) {
        edge += row[i] / 6.;
        sky += row[35 - i] / 6.;
    }
    if (!rod) {
        double half = .5 * (sky + edge);
        for (int i = 0; i < 35; ++i) {
            if (row[i] < half && row[i + 1] >= half) {
                return {i - 17.5 + (half - row[i]) / (row[i + 1] - row[i]), sky - edge};
            }
        }
        throw std::runtime_error("Missing half-height crossing");
    }
    // Weight the dark ridge more strongly than the shoulders of the PSF.
    double mass = 0., moment = 0., peak = 0.;
    for (int i = 0; i < 36; ++i) {
        double darkness = std::max(0., sky - row[i]);
        double w = darkness * std::sqrt(darkness);
        mass += w;
        moment += (i - 17.5) * w;
        peak = std::max(peak, darkness);
    }
    return {moment / std::max(1.e-6, mass), peak};
}

void check(const Gpu &gpu) {
    std::vector<_Float16> light(count * 4);
    for (int i = 0; i < count; ++i) {
        int x = i % 1920, band = i / 1920 / 135;
        int width = band < 4 ? 384 : 1 << (band - 4);
        int edge = std::max(384 - x, x - 1535);
        bool body = edge > 0 && edge <= width;
        std::fill_n(&light[4 * i], 3, _Float16(body ? .03125f : .5f));
        light[4 * i + 3] = _Float16(body ? -ranges[band] : 65504.f);
    }
    CameraPipeline camera;
    camera.hdr.upload(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT, light.data(),
                      light.size() * sizeof(_Float16));
    camera.final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    camera.createOptics(gpu);
    Buffer copy;
    copy.create(gpu, count * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    bool failed = false;
    unsigned frame = 0;
    for (bool wide : {false, true}) {
        double f = wide ? 740. : 1575.;
        for (int mode = 0; mode < 4; ++mode) {
            Profile base[8][2]{};
            double errors[2]{};
            int lost = 0;
            for (int k = 0; k <= 16; ++k) {
                int rate = k % 2 ? -(k + 1) / 2 : k / 2;
                auto old = pose(-1. / 30., mode, rate, f);
                camera.optics.sampling.reset();
                for (int pass = 0; pass < 2; ++pass) {
                    auto p = pass ? pose(0., mode, rate, f) : old;
                    auto &s = camera.optics.sampling;
                    s.advance(size, p.eye, p.body, {}, pass / 30.);
                    // Enable the readout, suppress history and freeze motion
                    // during exposure. Leave tone mapping and delivery active.
                    s.data.filter = {0., 0., pass ? .99999f : 1.f, 1.f};
                    s.data.sensor = {0., 0., float(Sensor::scanSeconds * 30.), -1.f};
                    auto cmd = gpu.begin();
                    camera.resolve(cmd, frame++ % framesInFlight, true, true, {}, nullptr,
                                   wide ? Projection::wide : Projection::rectified);
                    if (pass) {
                        camera.final.readback(cmd, copy);
                    }
                    gpu.finish(cmd);
                }
                for (int j = 0; j < 8; ++j) {
                    for (int s = 0; s < 2; ++s) {
                        int x = s ? 1536 : 384, y = 67 + j * 135, side = s ? -1 : 1;
                        auto e =
                            measure(static_cast<const uint8_t *>(copy.ptr), x, y, side, j >= 4);
                        if (!k) {
                            base[j][s] = e;
                            continue;
                        }
                        double move = side * shift(old, wide, f, x, y, ranges[j]);
                        errors[j >= 4] += std::abs(e.centre - base[j][s].centre - move) / 128.;
                        lost += e.contrast < .25 * base[j][s].contrast;
                    }
                }
            }
            std::printf("%s mode %d  step %.3f px  rod %.3f px  lost %d\n",
                        wide ? "wide" : "rectified", mode, errors[0], errors[1], lost);
            failed |= !(errors[0] < .45 && errors[1] < .45 && lost == 0);
        }
    }
    if (failed) {
        throw std::runtime_error("Moving foreground lost coverage or registration");
    }
}
} // namespace

int main() try {
    fly::Gpu gpu;
    gpu.open();
    check(gpu);
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
