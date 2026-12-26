#include "chase.hpp"
#include "mount.hpp"
#include <cstdio>
#include <stdexcept>

using namespace fly;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

constexpr double dt = 1. / 240.;

double change(V3 a, V3 b) {
    return std::atan2(length(cross(a, b)), dot(a, b));
}

double horizon(const Axes &a) {
    return std::atan2(-a.right.z, a.up.z);
}
} // namespace

int main() try {
    double maxRoll = 0., maxTilt = 0., maxStep = 0., lowest = 0.;
    for (int i = -720; i <= 720; ++i) {
        double bank = rad(.25 * i);
        auto body = orientation(0, 0, bank);
        auto offset = chase::initial(body);
        Axes view = chase::look(body, offset, {}, 0, 0);
        auto basis = chase::level(body, offset);
        double tilt = std::abs(horizon(view));
        if (std::abs(i) <= 120) {
            maxRoll = std::max(maxRoll, tilt);
        }
        maxTilt = std::max(maxTilt, tilt);
        require(std::isfinite(tilt) && std::abs(dot(view.right, view.up)) < 1e-12, "Invalid basis");
        double fov = 2. * std::atan(std::tan(rad(36)) * 9. / 16.);
        Point target = Point{} + basis.world({0, -.52, .40});
        Camera c{target - view.forward * chase::distance(17.4, offset),
                 followFrame(view, fov, true), fov};
        auto lens = c.lens(16. / 9.);
        require(std::abs(lens.project(target - c.eye).y - .24) < 2e-6, "Target slipped");
        for (double side : {-1., 1.}) {
            auto tip = Point{} + body.world({side * wyvern::span * .5, .1, 0});
            lowest = std::max(lowest, lens.project(tip - c.eye).y);
        }
    }
    require(maxRoll < rad(1.) && maxTilt > rad(24.) && maxTilt < rad(28.),
            "Unexpected roll response");
    require(lowest < 1., "Wingtip left frame");
    for (int scenario = 0; scenario < 5; ++scenario) {
        Rotation before{};
        float offset = 0.;
        auto last = orientation(0, -rad(11.5));
        for (int i = 1; i <= 3600; ++i) {
            double t = i * dt;
            double phase = std::min(t, 12.);
            Rotation after;
            switch (scenario) {
            case 0:
                after = attitude(0, 0, rad(180.) * phase);
                break;
            case 1:
                after = attitude(0, rad(60.) * phase);
                break;
            case 2:
                after = attitude(0, -rad(60.) * phase);
                break;
            case 3:
                after = attitude(rad(20.) * phase, rad(90.) * std::sin(phase), rad(150.) * phase);
                break;
            default:
                after = attitude(0, rad(90.) * std::min(1., t), rad(180.) * phase);
            }
            if (i % 2) {
                after = {-after.w, -after.v};
            }
            offset = chase::advance(offset, before, after, dt);
            auto view = chase::look(after.axes(), offset, {}, 0, 0);
            double step = std::max(change(last.right, view.right), change(last.up, view.up));
            require(std::isfinite(step) && step < rad(.88), "Discontinuous roll");
            maxStep = std::max(maxStep, step);
            before = after;
            last = view;
        }
        if (scenario != 4) {
            require(std::abs(horizon(last)) < rad(.02), "Did not settle");
        }
    }
    std::printf("Chase horizon at 0–30° bank ≤%.3f°, peak %.2f°, max 240 Hz step %.3f°, lowest tip "
                "%.2f%%\n",
                maxRoll / rad(1), maxTilt / rad(1), maxStep / rad(1), 50. * (lowest + 1.));
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
