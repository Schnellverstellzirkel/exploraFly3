#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <vector>

// Unresolved leaf area underneath the sparse explicit shoots.
// The 2.5 m ground sample retains its measured fine-scale colour and
// orientation. Integrate projected foliage and its physical self-shadow.
namespace regional {
namespace sward {
constexpr double span = 2.5;
constexpr int side = 4096, bins = 4096;
constexpr double pitch = span / side, heightBins = bins / .16;
using Moment = std::array<double, 4>;

struct Stream {
    uint32_t key = 0x9d3e779du;

    double operator()() {
        key = key * 747796405u + 2891336453u;
        uint32_t b = ((key >> ((key >> 28u) + 4u)) ^ key) * 277803737u;
        return double(b ^ (b >> 22u)) * (1. / 4294967296.);
    }
};

struct Canopy {
    // Twelve bits of height, two 7-bit tangent components and one
    // 6-bit leaf age. The height serves as the visibility key.
    std::vector<uint32_t> crown = std::vector<uint32_t>(side * side);
    std::array<double, bins> density{};
    std::array<double, bins> exposure{};

    // Along a circular leaf arc, rasterize linearly tapered pieces
    // in the actual tangent frame, including drooping old leaves.
    void strip(double x, double y, double z, double c, double s, double theta, double ds,
               double first, double last, uint32_t age) {
        double vertical = std::cos(theta), horizontal = std::sin(theta);
        double dz = vertical * ds, shift = horizontal * ds;
        density[int((z + .5 * dz) * heightBins)] += .5 * (first + last) * ds / (span * span);
        double u = x / pitch - .5, v = y / pitch - .5;
        double reach = shift / pitch;
        double endU = u + c * reach, endV = v + s * reach;
        double a = first * (.5 / pitch), b = last * (.5 / pitch);
        double w = std::max(a, b);
        int x0 = int(std::floor(std::min(u, endU) - w)), x1 = int(std::ceil(std::max(u, endU) + w));
        int y0 = int(std::floor(std::min(v, endV) - w)), y1 = int(std::ceil(std::max(v, endV) + w));
        auto code = [](double t) { return uint32_t(std::lround(63. + 63. * t)); };
        uint32_t base = (code(-c * vertical) << 13u) | (code(-s * vertical) << 6u) | age;
        for (int j = y0; j <= y1; ++j) {
            auto row = crown.data() + (j & (side - 1)) * side;
            for (int i = x0; i <= x1; ++i) {
                double along = (i - u) * c + (j - v) * s;
                if (along < 0. || along >= reach) {
                    continue;
                }
                double t = along / reach;
                double across = (i - u) * s - (j - v) * c;
                if (std::abs(across) > a + (b - a) * t) {
                    continue;
                }
                auto layer = uint32_t((z + dz * t) * heightBins);
                auto &texel = row[i & (side - 1)];
                texel = std::max(texel, base | (layer << 20u));
            }
        }
    }

    void grow() {
        Stream rand;
        constexpr double turn = 2. * std::numbers::pi;
        constexpr int count = 25000, segments = 12;
        for (int i = 0; i < count; ++i) {
            double px = rand() * span, py = rand() * span, az = rand() * turn;
            double size = rand();
            for (int blade = 0; blade < 4; ++blade) {
                double old = (blade + rand()) * .25;
                double angle = az + blade * std::numbers::pi + (rand() - .5) * 1.48;
                double c = std::cos(angle), s = std::sin(angle);
                double l = .0644 + .0813 * (.50 * size + .25 * rand() + .25 * (1. - old));
                double width = .00241 + .00160 * rand();
                double start = .04 + .25 * rand();
                double bend = .30 + 1.98 * old + .48 * (rand() - .5);
                double x = px, y = py, z = 0.;
                double ds = l / segments;
                double first = width * .54;
                for (int k = 0; k < segments; ++k) {
                    double t = (k + 1.) / segments;
                    double a = start + bend * (k + .5) / segments;
                    double last = width * std::min({1., .54 + 2.3 * t, 3.8 * (1. - t)});
                    strip(x, y, z, c, s, a, ds, first, last, uint32_t(old * 64.));
                    x += c * (ds * std::sin(a));
                    y += s * (ds * std::sin(a));
                    z += ds * std::cos(a);
                    first = last;
                }
            }
        }
        // Spherical leaf-angle projection G=1/2. Cosine-weighted sky
        // integral of exp(-G*L/mu) over the leaf area above a point.
        double above = 0.;
        for (int k = bins - 1; k >= 0; --k) {
            above += .5 * density[k];
            constexpr int samples = 32;
            for (int i = 0; i < samples; ++i) {
                double mu = (i + .5) / samples;
                exposure[k] += 2. * mu * std::exp(-.5 * above / mu) / samples;
            }
            above += .5 * density[k];
        }
        std::printf("Canopy · %d shoots · LAI %.5f · ground sky %.5f\n", count, above, exposure[0]);
    }

    void integrate(std::vector<Moment> &scan) const {
        constexpr int n = 1024, step = side / n;
        double total = 0., fallen = 0.;
        for (int j = 0; j < n; ++j) {
            for (int i = 0; i < n; ++i) {
                Moment moment{};
                for (int v = 0; v < step; ++v) {
                    for (int u = 0; u < step; ++u) {
                        auto p = crown[(j * step + v) * side + i * step + u];
                        double sky = exposure[p >> 20u];
                        double nx = p ? (int((p >> 13u) & 127u) - 63) / 63. : 0.;
                        double ny = p ? (int((p >> 6u) & 127u) - 63) / 63. : 0.;
                        double nz = std::sqrt(std::max(0., 1. - nx * nx - ny * ny));
                        // Upper and lower leaf faces receive complementary
                        // projected sky fractions. Include one diffuse bounce.
                        double volume = sky + .055 * (1. - sky);
                        double light = volume * (.75 + .25 * nz);
                        moment[0] += light * nx;
                        moment[1] += light * ny;
                        moment[2] += light;
                        moment[3] += light * (.5 - double(p & 63u) / 63.);
                        fallen += !p;
                    }
                }
                auto &field = scan[j * n + i];
                double y = moment[2] / (step * step);
                field[0] = field[0] * y + .5 * field[2] * moment[0] / (step * step);
                field[1] = field[1] * y + .5 * field[2] * moment[1] / (step * step);
                field[2] *= y;
                field[3] += .08 * moment[3] / moment[2];
                total += y;
            }
        }
        std::printf("Canopy · sky %.5f · ground visible %.5f\n", total / (n * n),
                    fallen / (side * side));
    }
};
} // namespace sward
} // namespace regional
