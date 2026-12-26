#include "rearcrop.hpp"
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

int main() {
    int misses = 0, count = 0;
    double bound = 0., ratio = 0.;
    auto sample = [](double v) { return v - std::floor(v); };
    for (int k = 1; k <= 1800; k++) {
        double t = k * 2.39996323;
        V3 e = RearCone::pivot + .113 * unit({std::sin(t), std::cos(t), std::sin(.62 * t)});
        auto centre = RearCamera::ray(e, 1.10 * std::cos(t * .51), 1.10 * std::sin(t * .19));
        V3 f = unit(centre.origin - e);
        V3 r = unit(cross(f, zenith));
        V3 up = cross(r, f);
        double roll = .36 * std::cos(t * .86);
        Axes axes{r * std::cos(roll) - up * std::sin(roll), f,
                  up * std::cos(roll) + r * std::sin(roll)};
        uint32_t width = 719 + uint32_t(1523 * sample(.44157 * k));
        double ty = std::tan(rad(1. + 80. * std::pow(sample(.13181 * k), 3.)) * .5);
        double tx = ty * width / 1080.;
        auto crop = RearWindow::fit(e, axes, tx, ty, width, 1080, 1920, 1088);
        if (crop.width) {
            ratio = std::max(ratio, std::abs(crop.view.width / crop.view.height -
                                             double(crop.width) / crop.height));
            if (crop.width > 1920 || crop.height > 1088 || crop.width % 16 || crop.height % 16) {
                return 2;
            }
        }
        auto check = [&](double u, double v) {
            if (u * u * u * u + v * v * v * v > 1.) {
                return;
            }
            auto [p, d] = RearCamera::ray(e, u, v);
            V3 q = axes.local(p - e);
            if (q.y <= 0. || std::abs(q.x) > q.y * tx || std::abs(q.z) > q.y * ty) {
                return;
            }
            count++;
            if (!crop.width) {
                misses++;
                return;
            }
            auto projected = crop.view.project(d);
            bound = std::max({bound, std::abs(projected.x), std::abs(projected.y)});
            if (!(std::abs(projected.x) <= 1 && std::abs(projected.y) <= 1 && projected.z > 0)) {
                misses++;
            }
        };
        for (int i = -24; i <= 24; i++) {
            for (int j = -12; j <= 12; j++) {
                check(i / 24., j / 12.);
            }
        }
    }
    std::printf("Mirror crop · 1800 cameras · %d rays · %d missed · max |NDC| %.6f · aspect "
                "residual %.3g\n",
                count, misses, bound, ratio);
    return misses || ratio > 1.e-12;
}
