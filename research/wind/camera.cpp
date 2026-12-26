#include "contact.detail.hpp"
#include <chrono>
#include <cstdio>
#include <filesystem>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 854892u;
    seed = 1664525u * seed + 1013904223u;
    return (seed + .5) / 4294967296.;
}

constexpr double margin = .6;

struct Boom {
    Point a, b;
};

double old(const Terrain &field, Boom boom) {
    double lift = 0.;
    for (int i = 1; i <= 8; ++i) {
        double t = i * .125;
        auto p = boom.a + (boom.b - boom.a) * t;
        lift = std::max(lift, (field.ground(p) + margin - p.z) / t);
    }
    return lift;
}

// Independent oracle. Clip the path against all triangles in the rectangle
// and reconstruct the height at the two ends of each surviving interval
// using the full R8 lake mask and the renderer team's ground function.
double reference(const Terrain &field, std::span<const uint8_t> water, Boom boom) {
    V3 p = boom.a - field.origin, q = boom.b - field.origin;
    double step = contact::spacing;
    double result = 0.;
    for (int j = int(std::min(p.y, q.y) / step); j <= int(std::max(p.y, q.y) / step); ++j) {
        for (int i = int(std::min(p.x, q.x) / step); i <= int(std::max(p.x, q.x) / step); ++i) {
            double u = p.x - i * step, v = p.y - j * step;
            double x = q.x - i * step, y = q.y - j * step;
            for (double sign : {-1., 1.}) {
                double lo = 0., hi = 1.;
                auto side = [&](double a, double b) {
                    if (a < 0 && b < 0) {
                        lo = 2.;
                    } else if (a < 0) {
                        lo = std::max(lo, a / (a - b));
                    } else if (b < 0) {
                        hi = std::min(hi, a / (a - b));
                    }
                };
                side(u, x);
                side(v, y);
                side(step - u, step - x);
                side(step - v, step - y);
                side((u - v) * sign, (x - y) * sign);
                if (lo > hi) {
                    continue;
                }
                for (double t : {lo, hi}) {
                    if (t <= 0.) {
                        continue;
                    }
                    Point r = boom.a + (boom.b - boom.a) * t;
                    double ground =
                        erosion::ground(field, r.x, r.y, water, 1. / contact::cuts).height;
                    result = std::max(result, (std::max(0., ground) + margin - r.z) / t);
                }
            }
        }
    }
    return result;
}

bool check(const char *file, bool bench) {
    Terrain t;
    t.load({&file, 1}, 1, {0x1p28 + .5, -0x1p28 - .5});
    std::vector<Lake> lakes;
    std::vector<uint8_t> water;
    resident::Runs runs;
    runs.find(t, lakes);
    runs.mask(t.width, t.height, water);
    ContactLakes guard;
    guard.assign(t, runs.spans);
    ContactSurface surface{&guard};
    std::vector<Boom> booms;
    for (int i = 0; i < 8192; ++i) {
        double x = (3 + (t.width - 7) * sample()) * gridStep;
        double y = (3 + (t.height - 7) * sample()) * gridStep;
        auto p = t.origin + V3{x, y, 0.};
        p.z = contactHeight(t, p, surface) + 1. + 8. * sample();
        auto d = orientation(2 * pi * sample(), rad(60 * sample() - 30)).forward;
        auto q = p + d * (i % 2 ? 17.4 : 22.);
        booms.push_back({p, q});
    }
    if (!bench) {
        int lifted = 0, missed = 0, extra = 0;
        double error = 0., gap = 0.;
        for (auto boom : booms) {
            auto expect = reference(t, water, boom);
            auto actual = cameraGroundLift(t, boom.a, boom.b, margin, surface);
            auto baseline = old(t, boom);
            error = std::max(error, std::abs(expect - actual));
            gap = std::max(gap, expect - baseline);
            lifted += expect > 1.e-3;
            missed += baseline + 1.e-3 < expect;
            extra += baseline > expect + 1.e-3;
        }
        std::printf(
            "%-20s lifted %4d · prior low %4d high %4d peak shortfall %.5f m · error %.5g m\n",
            file, lifted, missed, extra, gap, error);
        return error < 1.e-4;
    }
    using clock = std::chrono::steady_clock;
    for (double altitude : {0., 100.}) {
        for (bool before : {true, false}) {
            if (before && altitude > 0.) {
                continue;
            }
            std::vector<double> times;
            times.reserve(booms.size());
            double sum = 0.;
            for (auto boom : booms) {
                boom.a.z += altitude;
                boom.b.z += altitude;
                auto start = clock::now();
                sum += before ? old(t, boom) : cameraGroundLift(t, boom.a, boom.b, margin, surface);
                times.push_back(
                    std::chrono::duration<double, std::micro>(clock::now() - start).count());
            }
            std::sort(times.begin(), times.end());
            auto at = [&](double f) { return times[int(times.size() * f)]; };
            std::printf("%-20s %s +%3.0f m · %.3f %.3f %.3f µs · sum %.1f\n", file,
                        before ? "eight" : "exact", altitude, at(.5), at(.95), at(.99), sum);
        }
    }
    return true;
}
} // namespace

int main(int argc, char **) {
    bool pass = true;
    for (auto path : {"assets/fjord.efh", "assets/olden.efh", "assets/skye.efh", "assets/dunes.efh",
                      "assets/canyon.efh", "assets/tundra.efh"}) {
        if (std::filesystem::exists(path)) {
            pass &= check(path, argc > 1);
        }
        if (argc > 1) {
            break;
        }
    }
    return !pass;
}
