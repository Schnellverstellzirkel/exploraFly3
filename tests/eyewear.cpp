#include "eyewear.hpp"
#include <cstdio>
#include <stdexcept>
using namespace fly;

int main() {
    double largest = 0;
    for (double aspect : {.5625, .75, 1., 16. / 9., 2.4}) {
        double v = eyewear::setZoom(1., -999., aspect);
        if (std::abs(eyewear::captureField(v, aspect) - eyewear::field(aspect)) > 1e-10) {
            throw std::runtime_error("Glasses crop changed across aspect ratios");
        }
        auto end = eyewear::setZoom(1., 999., aspect);
        if (std::abs(eyewear::captureField(end, aspect) - end) > 1.e-10) {
            throw std::runtime_error("Glasses reduced inspection zoom");
        }
        auto ratio = [&]() { return eyewear::focalRatio(v, aspect); };
        if (std::abs(2. * std::atan(ratio()) - eyewear::wide) > 1.e-12) {
            throw std::runtime_error("Wrong wide lens stop");
        }
        for (int i = 1; i <= 180; ++i) {
            double old = ratio();
            v = eyewear::setZoom(old, .25, aspect);
            if (ratio() > old + 1.e-12) {
                throw std::runtime_error("Reversed zoom");
            }
            if (ratio() < std::tan(.5 * eyewear::horizontal) &&
                std::abs(eyewear::lookGain(ratio()) / ratio() -
                         1. / std::tan(.5 * eyewear::horizontal)) > 1.e-12) {
                throw std::runtime_error("Telephoto sensitivity changed");
            }
        }
        if (std::abs(2. * std::atan(ratio()) - eyewear::narrow) > 1.e-12) {
            throw std::runtime_error("Wrong long lens stop");
        }
        for (int n = -180; n <= 180; n += 3) {
            AirView plane{};
            plane.centre = {180000.112, -92003.14, 4700.9};
            plane.axes = orientation(rad(n), rad(.16 * n), rad(.68 * n));
            const Camera c =
                eyewear::view(plane, eyewear::field(aspect), rad(.72 * n), rad(.31 * n));
            const auto eye = plane.centre + plane.axes.world(wyvern::eye + eyewear::pivot);
            double diff = std::abs(norm2(c.eye - eye) - norm2(eyewear::corner - eyewear::pivot));
            if (diff > 1e-10) {
                throw std::runtime_error("Spectacle baseline changed");
            }
            if (!n && norm2(c.eye - (plane.centre +
                                     plane.axes.world(wyvern::eye + eyewear::corner))) > 1e-18) {
                throw std::runtime_error("Neutral view misaligned");
            }
            const auto lens = c.lens(aspect);
            for (bool chase : {false, true}) {
                Camera following = c;
                following.axes = followFrame(c.axes, following.verticalFov, chase);
                auto centre = following.lens(aspect).project(c.axes.forward * 17.4);
                const double targetY = chase ? .62 : .565;
                if (std::abs(centre.x) > 1.e-6 || std::abs(.5 + .5 * centre.y - targetY) > 1.e-6) {
                    throw std::runtime_error("Follow camera composition changed");
                }
            }
            double angle = std::acos(dot(lens.ray(-1, 0), lens.ray(1, 0)));
            largest = std::max(largest, std::abs(deg(angle - eyewear::horizontal)));
            for (int y = -2; y <= 2; ++y) {
                for (int x = -2; x <= 2; ++x) {
                    auto p = lens.project(lens.ray(x * .5, y * .5) * 7.);
                    if (std::hypot(p.x - x * .5, p.y - y * .5) > 1.e-6) {
                        throw std::runtime_error("Projection and ray disagree");
                    }
                }
            }
        }
    }
    printf("605 pilot attitudes · maximum angle mismatch %.8f deg\n", largest);
    return largest > 1.e-5;
}
