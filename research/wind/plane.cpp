#include "contact.plane.hpp"
#include <chrono>
#include <cstdio>

using namespace fly;

namespace {
double sample() {
    static uint32_t seed = 2803u;
    seed = seed * 1664525u + 1013904223u;
    return (seed + .5) / 4294967296.;
}

// For one rotation about +Y, height is linear drift plus a sinusoid.
// Split analytically at all stationary points, then bisect monotone spans.
struct Wave {
    double offset, speed, radius, phase, angle;

    double height(double t) const {
        return offset + speed * t + radius * std::cos(phase + t * angle);
    }

    double first() const {
        if (height(0.) <= 1.e-12) {
            return 0.;
        }
        double points[12]{};
        int count = 1;
        if (std::abs(speed) <= radius * angle) {
            double a = std::asin(speed / (radius * angle));
            for (int j = -1; j <= 2; ++j) {
                for (double b : {a, pi - a}) {
                    double t = (b + 2 * pi * j - phase) / angle;
                    if (t > 0 && t < 1.) {
                        points[count++] = t;
                    }
                }
            }
        }
        points[count++] = 1.;
        for (int i = 1; i < count; ++i) {
            for (int j = i; j > 0 && points[j] < points[j - 1]; --j) {
                std::swap(points[j - 1], points[j]);
            }
        }
        for (int i = 1; i < count; ++i) {
            double lo = points[i - 1], hi = points[i];
            double d = height(hi);
            if (d > 1.e-12) {
                continue;
            }
            if (d >= -1.e-12) {
                return hi;
            }
            for (int j = 0; j < 52; ++j) {
                double m = (lo + hi) * .5;
                if (height(m) > 0.) {
                    lo = m;
                } else {
                    hi = m;
                }
            }
            return hi;
        }
        return 2.;
    }
};

struct Case {
    Airframe a, b;
    contact::Piece piece{};
    contact::Vertex vertex{};
    Wave wave{};

    explicit Case(int trial) {
        double angle = trial % 2 ? .01 + sample() * (pi - .01) : .0001 + sample() * .018;
        double phase = (2 * sample() - 1.) * pi;
        double radius = .34 + 6.7 * sample(), z = 10. * sample(), drift = 12. * sample() - 8.;
        if (trial % 4 == 0 || trial % 4 == 1) {
            phase = pi - angle * (.1 + .8 * sample());
            z = radius;
            drift = 0.;
        }
        vertex = {float(radius * std::sin(phase)), 0.f, float(radius * std::cos(phase))};
        radius = length(vertex.position());
        phase = std::atan2(double(vertex.x), double(vertex.z));
        if (trial % 4 < 2) {
            z = radius + (trial % 8 < 4 ? 0. : 3.e-6);
        }
        wave = {z, drift, radius, phase, angle};
        a.location.z = z;
        b.location.z = z + drift;
        b.pose = spin(north * angle);
        piece.radius = radius;
        piece.count = 1;
    }

    contact::Witness run() const {
        contact::Body body(a, b, {0, 0, a.location.z});
        contact::Motion motion(body, piece);
        contact::Witness hit;
        contact::plane::sweep(motion, body.segment(0, 1), &vertex, 0., hit);
        return hit;
    }
};
} // namespace

int main(int argc, char **) {
    constexpr int n = 100000;
    int hits = 0, early = 0, late = 0, clear = 0;
    double gap = 0., drift = 0., grazing = 0.;
    for (int i = 0; i < n; ++i) {
        Case c(i);
        auto hit = c.run();
        double t = c.wave.first();
        if (t <= 1.) {
            ++hits;
            late += hit.time > t + 1.e-10;
            if (i % 4 < 2) {
                grazing = std::max(grazing, t - hit.time);
            } else {
                drift = std::max(drift, t - hit.time);
            }
        } else {
            ++clear;
            early += hit.time <= 1.;
        }
        if (hit.time <= 1.) {
            gap = std::max(gap, c.wave.height(hit.time));
        }
    }
    std::printf(
        "Plane arcs · %d hits, %d clear · %d late, %d false alarms · max clearance %.4g m\n", hits,
        clear, late, early, gap);
    std::printf("Time bias at 240 Hz · crossing %.5f µs · tangency %.5f µs\n", drift * 1.e6 / 240,
                grazing * 1.e6 / 240);
    if (argc > 1) {
        std::array<double, 512> ns{};
        double sum = 0.;
        for (auto &dt : ns) {
            constexpr int count = 48;
            std::vector<Case> tests;
            tests.reserve(count);
            for (int i = 0; i < count; ++i) {
                tests.emplace_back(i);
            }
            auto start = std::chrono::steady_clock::now();
            for (auto &c : tests) {
                sum += c.run().time;
            }
            dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() *
                 1.e9 / count;
        }
        std::sort(ns.begin(), ns.end());
        std::printf("Single vertex arcs ns median %.2f p95 %.2f p99 %.2f · %.3f\n", ns[256],
                    ns[486], ns[506], sum);
    }
    return late || early || gap > 2.1e-8;
}
