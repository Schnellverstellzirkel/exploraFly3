// Sweep actual height data in double precision. Compare encodings on fractional
// receiver locations, including interpolation, independent of GPU rounding.
#include "shadow.hpp"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace fly;

namespace {
struct Receiver {
    double x, y;
};

struct Beam {
    double upper, lower, h;

    double mid() const { return (upper + lower) * .5; }

    double radius() const { return (lower - upper) * .5 + 1.6; }
};

double smooth(double t) {
    double s = std::clamp(.5 * t + .5, 0., 1.);
    return s * s * (3. - 2. * s);
}

double half(double x) {
    return double(_Float16(x));
}

double unorm8(double x) {
    return std::round(std::clamp(x, 0., 1.) * 255.) / 255.;
}

double fixed(double x, int bits) {
    double step = std::ldexp(1., 12 - bits);
    return std::round(std::clamp(x, -128., 3968. - step) / step) * step;
}

double mini(double x, int mantissa) {
    // Implicit leading bit. Encode absolute values from 2^-3 to 2^13.
    // Subtracting the small offset after decoding gives exact zero.
    constexpr int start = (127 - 3) << 23;
    int mask = (1 << (23 - mantissa)) - 1;
    int v = std::bit_cast<int>(float(std::abs(x) + .125));
    int q = std::clamp((v + mask / 2 + 1 - start) >> (23 - mantissa), 0, (16 << mantissa) - 1);
    float r = std::bit_cast<float>(start + (q << (23 - mantissa)));
    return std::copysign(r - .125, x);
}

struct Errors {
    double mean{}, sum2{}, worst{};
    int n{}, large{};

    void add(double truth, double value) {
        double e = std::abs(truth - value);
        mean += e;
        sum2 += e * e;
        worst = std::max(worst, e);
        ++n;
        large += e > .05;
    }

    void show() const {
        printf("%8.6f %8.6f %8.6f %7.4f%%", mean / n, sqrt(sum2 / n), worst, 100. * large / n);
    }
};

enum Code {
    Half,
    Absolute,
    Coverage,
    Normalized,
    Normalize2,
    Normalize3,
    Gather15,
    Gather16,
    GatherLog,
    GatherRatio,
    GatherFast,
    Count
};

constexpr const char *names[] = {"half",      "absolute",  "coverage",  "norm4",
                                 "norm2",     "norm6",     "gather15",  "gather16",
                                 "gatherLog", "gatherRat", "gatherFast"};

struct Result {
    double g, air;
};

Result encode(Code code, const std::array<Beam, 4> &quad, const double *w, double surface,
              double z) {
    double mid = 0, radius = 0, ground = 0;
    for (int i = 0; i < 4; i++) {
        auto b = quad[i];
        double d = b.h + 1 - b.mid();
        switch (code) {
        case Half:
            mid += w[i] * (half(b.lower) + half(b.upper)) * .5;
            radius += w[i] * (1.6 + (half(b.lower) - half(b.upper)) * .5);
            ground += w[i] * (1. - .5 * (half(b.lower - b.h) + half(b.upper - b.h)));
            break;
        case Absolute:
            mid += w[i] * (fixed(b.lower, 16) + fixed(b.upper, 16)) * .5;
            radius += w[i] * (1.6 + .5 * (fixed(b.lower, 16) - fixed(b.upper, 16)));
            break;
        case Coverage:
        case Normalized:
        case Normalize2:
        case Normalize3: {
            mid += w[i] * fixed(b.mid(), 16);
            radius += w[i] * unorm8(std::log2(b.radius() / 1.6) / 11.);
            double span = code == Normalize3 ? 6. : code == Normalize2 ? 2. : 4.;
            ground += w[i] * (code == Coverage
                                  ? unorm8(smooth(d / b.radius()))
                                  : span * (2. * unorm8(.5 + .5 * d / (b.radius() * span)) - 1.));
            break;
        }
        case Gather15:
        case Gather16:
            mid += w[i] * fixed(b.mid(), code == Gather16 ? 16 : 15);
            radius += w[i] * (1.6 + .5 * mini(b.lower - b.upper, 4));
            ground += w[i] * mini(d, code == Gather16 ? 3 : 4);
            break;
        case GatherLog:
        case GatherRatio:
        case GatherFast: {
            mid += w[i] * fixed(b.mid(), 15);
            double f = std::round(std::log2(b.radius() / 1.6) * 127. / 11.);
            double r = 1.6 * std::exp2(f * 11. / 127.);
            if (code == GatherFast) {
                constexpr int base = std::bit_cast<int>(1.6f);
                constexpr int delta = (11 * (1 << 23) + 63) / 127;
                int q = (std::bit_cast<int>(float(b.radius())) - base + delta / 2) / delta;
                r = std::bit_cast<float>(base + q * delta);
            }
            radius += w[i] * r;
            ground += w[i] * (code == GatherRatio ? r * mini(d / b.radius(), 5) : mini(d, 5));
            break;
        }
        default:
            std::abort();
        }
    }
    if (code >= Coverage && code <= Normalize3) {
        radius = 1.6 * std::exp2(radius * 11.);
    }
    double light = 0.;
    switch (code) {
    case Coverage:
        light = ground;
        break;
    case Normalized:
    case Normalize2:
    case Normalize3:
        light = smooth(ground);
        break;
    case Absolute:
        light = smooth((surface + 1. - mid) / radius);
        break;
    case Half: {
        double r = 0;
        for (int i = 0; i < 4; i++) {
            auto b = quad[i];
            r += w[i] * (1.6 + .5 * (half(b.lower - b.h) - half(b.upper - b.h)));
        }
        light = smooth(ground / r);
        break;
    }
    default:
        light = smooth(ground / radius);
        break;
    }
    return {light, smooth((z + .7 - mid) / radius)};
}

struct Rand {
    uint32_t state{0x36c81d2fu};

    double uniform() {
        state = 1664525u * state + 1013904223u;
        return (double(state) + .5) * 0x1p-32;
    }
};

double groundAt(const Heights &z, double x, double y) {
    x = std::clamp(x, 0., gridSide - 1.);
    y = std::clamp(y, 0., gridSide - 1.);
    int a = std::min(int(x), gridSide - 2), b = std::min(int(y), gridSide - 2);
    auto get = [&](int j) {
        int i = j * gridSide + a;
        return std::lerp(altitude(z[i]), altitude(z[i + 1]), x - a);
    };
    return std::max(0., std::lerp(get(b), get(b + 1), y - b));
}

struct Stats {
    std::array<Errors, Count> land, air;
    int n{};

    void add(const std::array<Beam, 4> &quad, double u, double v, double surface, Rand &r) {
        double w[]{(1. - u) * (1. - v), u * (1. - v), (1. - u) * v, u * v};
        double mid = 0, radius = 0, relative = 0;
        for (int i = 0; i < 4; i++) {
            mid += w[i] * quad[i].mid();
            radius += w[i] * quad[i].radius();
            relative += w[i] * (quad[i].h + 1. - quad[i].mid());
        }
        double z = mid + (2. * r.uniform() - 1.) * radius - .7;
        auto lit = smooth(relative / radius);
        auto airborne = smooth((z + .7 - mid) / radius);
        for (int i = 0; i < Count; i++) {
            auto encoded = encode(Code(i), quad, w, surface, z);
            if (surface > 0) {
                land[i].add(lit, encoded.g);
            }
            if (z >= surface) {
                air[i].add(airborne, encoded.air);
            }
        }
        ++n;
    }

    void show() const {
        printf("out of %d quads, land %d, airborne penumbra %d\n", n, land[0].n, air[0].n);
        printf(
            "                 land visibility error             airborne near-boundary error\n"
            "            MAE      RMS      max     >5%%         MAE      RMS      max      >5%%\n");
        for (int i = 0; i < Count; i++) {
            printf("%-9s ", names[i]);
            land[i].show();
            printf("    ");
            air[i].show();
            printf("\n");
        }
    }
};

void measure(Stats &stats, const Heights &z, int rays, Rand &r) {
    for (auto sun : std::array<Receiver, 9>{{{0., 3.},
                                             {45., 13.},
                                             {67., 7.},
                                             {-110., 24.},
                                             {142., 32.},
                                             {179., 54.},
                                             {-53.05, 1.},
                                             {94., 2.},
                                             {263., 70.}}}) {
        auto cfg = Sweep::forSun({gridSide, gridSide}, orientation(rad(sun.x), rad(sun.y)).forward);
        auto ax = cfg.axis;
        int n = cfg.lineCount({gridSide, gridSide});
        for (int k = 0; k < rays; k++) {
            int row = int((k + r.uniform()) * n / rays) - int(cfg.slopes.z);
            double upper[2]{-4096, -4096}, lower[2]{-4096, -4096};
            std::array<Beam, 4> quad{};
            int valid = 0;
            for (int i = 0; i < gridSide; i++) {
                double a = ax.w + i * ax.y, b = row + double(i) * ax.z;
                if (b < 0 || b >= gridSide - 1) {
                    valid = 0;
                    continue;
                }
                for (int j = 0; j < 2; j++) {
                    double h = ax.x ? groundAt(z, b + j, a) : groundAt(z, a, b + j);
                    quad[2 * j] = quad[2 * j + 1];
                    quad[2 * j + 1] = Beam{upper[j], lower[j], h};
                    upper[j] = std::max(h, upper[j]) - cfg.slopes.x;
                    lower[j] = std::max(h, lower[j]) - cfg.slopes.y;
                }
                if (++valid < 3 || i % 7) {
                    continue;
                }
                double u = r.uniform(), v = r.uniform();
                double x = a - (1. - u) * ax.y, y = b - (1. - u) * ax.z + v;
                double surface = ax.x ? groundAt(z, y, x) : groundAt(z, x, y);
                stats.add(quad, u, v, surface, r);
            }
        }
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 4) {
        throw std::runtime_error("envelopes <terrain.efh> [rays] [seed]");
    }
    int rays = argc >= 3 ? atoi(argv[2]) : 64;
    if (rays < 1 || rays > 512) {
        throw std::runtime_error("rays out of range");
    }
    Rand r;
    if (argc == 4) {
        r.state = uint32_t(atoi(argv[3]));
    }
    Stats stats;
    auto z = loadHeights(argv[1]);
    measure(stats, z, rays, r);
    stats.show();
    return stats.land[GatherLog].sum2 < stats.land[GatherLog].n * .000004 &&
                   stats.air[GatherLog].sum2 < stats.air[GatherLog].n * .000036
               ? 0
               : 1;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
