#include "seat_fabric.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace fly::wyvern;

namespace {
void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

using Clock = std::chrono::steady_clock;

struct Slope {
    double u, v;
};

double inner(Slope a, Slope b) {
    return a.u * b.u + a.v * b.v;
}

constexpr double tile = SeatFinish::period;

Slope sample(const SeatFinish &map, double x, double y) {
    constexpr int n = SeatFinish::width;
    auto bend = [](double u, double v) {
        return u + .00039 * std::sin(313. * v + 144. * u) +
               .000073 * std::sin(1596. * u + 1022. * v);
    };
    double u = bend(x, y) * n / tile - .5, v = bend(y, x) * n / tile - .5;
    int i = int(std::floor(u)), j = int(std::floor(v));
    auto at = [&](int a, int b, int c) {
        return double(map.atlas[((j + b) & (n - 1)) * n + ((i + a) & (n - 1))][c]) - 128.;
    };
    auto mix = [&](int c) {
        return std::lerp(std::lerp(at(0, 0, c), at(1, 0, c), u - i),
                         std::lerp(at(0, 1, c), at(1, 1, c), u - i), v - j);
    };
    return {mix(0), mix(1)};
}

// A raw repeat lookup gives a normalized dot product of 1 after
// translation by one tile. Measure what remains of that repetition
// with the same curved chart as the production head pad.
double repeat(const SeatFinish &map, double dx, double dy) {
    double p = 0, q = 0, c = 0;
    for (int j = 0; j < 197; j++) {
        for (int i = 0; i < 241; i++) {
            double x = (i - 120) * .000743, y = (j - 98) * .000789;
            auto a = sample(map, x, y), b = sample(map, x + dx, y + dy);
            p += inner(a, a);
            q += inner(b, b);
            c += inner(a, b);
        }
    }
    return c / std::sqrt(p * q);
}

void check(const SeatFinish &map) {
    size_t count = 0;
    double initialEnergy = 0., initialTint = 0.;
    std::printf("width    mean du    mean dv    tint    E[g²]     residual   clipped\n");
    for (int dim = SeatFinish::width; dim > 0; dim /= 2) {
        double u = 0, v = 0, tint = 0, moment = 0, resolved = 0, clipped = 0;
        for (int j = 0; j < dim * dim; j++) {
            auto p = map.atlas.at(count++);
            double du = (p[0] - 128) / 255., dv = (p[1] - 128) / 255.;
            u += du;
            v += dv;
            tint += p[2] / 127.;
            moment += p[3] / 960.;
            resolved += du * du + dv * dv;
            clipped += p[0] == 0 || p[0] == 255 || p[1] == 0 || p[1] == 255 || p[3] == 255;
        }
        double k = 1. / (dim * dim);
        std::printf("%5d   % .6f  % .6f  %.5f  %.7f  % .7f  %.6f\n", dim, u * k, v * k, tint * k,
                    moment * k, (moment - resolved) * k, clipped * k);
        if (dim == SeatFinish::width) {
            initialEnergy = moment * k;
            initialTint = tint * k;
        }
        require(std::max(std::abs(u * k), std::abs(v * k)) < 1. / 255., "biased grain");
        require(std::abs(tint * k - initialTint) <= 1. / 127., "colour drift");
        require(std::abs(moment * k - initialEnergy) <= 1. / 960., "energy drift");
        require((moment - resolved) * k >= -1. / 960., "negative unresolved energy");
        require(clipped * k < .001, "clipped grain");
    }
    require(initialEnergy > .001 && initialTint > .8, "missing grain");
    require(count == map.atlas.size(), "wrong mip layout");
    double r = repeat(map, tile, 0), s = repeat(map, 0, tile);
    std::printf("%zu bytes, RMS slope %.4f, residual correlation x %.4f y %.4f\n",
                count * sizeof(SeatFinish::Texel), std::sqrt(initialEnergy), r, s);
    require(std::abs(r) < .5 && std::abs(s) < .5, "visible translation");
}

void timing() {
    std::array<double, 21> times;
    size_t checksum = 0;
    for (auto &t : times) {
        auto begin = Clock::now();
        SeatFinish baked;
        t = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
        checksum += baked.atlas.back()[2];
    }
    std::sort(times.begin(), times.end());
    std::printf("Generate all mips in us, 21 runs | p50 %.2f p95 %.2f max %.2f | check %zu\n",
                times[10], times[19], times.back(), checksum);
}
} // namespace

int main(int argc, char **) try {
    check(SeatFinish{});
    if (argc > 1) {
        timing();
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "Seat fabric: %s\n", e.what());
    return 1;
}
