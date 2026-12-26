#include "rearview.hpp"
#include <chrono>
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;

struct Quality {
    double sum{}, worst{};
    int count{};

    void add(double pixels) {
        sum += pixels * pixels;
        worst = std::max(worst, pixels);
        ++count;
    }

    void show(const char *label) const {
        printf("%s · %d tests · RMS %.3f pixels · max %.3f pixels\n", label, count,
               std::sqrt(sum / count), worst);
    }
};

V3 refine(V3 point, V3 observer, V3 centre, int iterations) {
    V3 sphere = mirrorCentre - mirrorNormal() * mirrorRadius;
    V3 d0 = unit(point - centre), m = centre - sphere;
    double h = dot(d0, m);
    V3 n =
        (m + d0 * (std::sqrt(h * h + mirrorRadius * mirrorRadius - norm2(m)) - h)) / mirrorRadius;
    V3 k = unit(cross(observer - sphere, point - sphere), {});
    n = unit(n - k * dot(k, n));
    for (int i = 0; i < iterations; i++) {
        V3 tangent = cross(k, n);
        V3 p = sphere + n * mirrorRadius;
        V3 v = unit(observer - p), d = unit(point - p);
        double vt = dot(tangent, v), dt = dot(tangent, d);
        double H = dot(n, v + d) + mirrorRadius * ((1. - vt * vt) / fly::length(observer - p) +
                                                   (1. - dt * dt) / fly::length(point - p));
        n = unit(n + tangent * ((vt + dt) / H));
    }
    return point - sphere - n * mirrorRadius;
}

int coneTest() {
    RearCone cone;
    double bound = 0., support = -1.;
    int misses = 0, count = 0;
    // Test a full ball of eye positions. These azimuths and lens taps
    // are independent of the rectangular grid used to fit the planes.
    for (int k = 0; k < 251; k++) {
        double h = 2. * (k + .5) / 251. - 1., r = std::sqrt(1. - h * h),
               a = k * pi * (3. - std::sqrt(5.));
        V3 observer =
            RearCone::pivot + RearCone::headRadius * V3{r * std::cos(a), r * std::sin(a), h};
        auto camera = RearCamera::fit(observer);
        auto check = [&](double u, double v) {
            auto [p, d] = RearCamera::ray(observer, u, v);
            V3 q = camera.project(d);
            bound = std::max({bound, std::abs(q.x), std::abs(q.y)});
            for (auto n : cone.planes) {
                support = std::max(support, dot(n, d));
            }
            misses += (cone.outside(p) || cone.outside(p + d * 100.));
            ++count;
        };
        for (int j = 0; j <= 16; j++) {
            for (int i = 0; i < 32; i++) {
                double u = (i + .3) / 16. - 1, v = (j + .7) / 8.5 - 1.;
                if (u * u * u * u + v * v * v * v <= 1.) {
                    check(u, v);
                }
            }
        }
        for (int j = 0; j < 197; j++) {
            double t = 2 * pi * j / 197., u = std::cos(t), v = std::sin(t);
            double f = 1. / std::sqrt(std::sqrt(u * u * u * u + v * v * v * v));
            check(u * f, v * f);
        }
    }
    printf("Rear · rays %d · image %.6f · support %.6f · %d misses\n", count, bound, support,
           misses);
    return misses || bound >= 1. || support > 0.;
}

int main() {
    Quality near, tail, all, refined, polished;
    double bounds = 0.;
    for (double x : {-.055, 0., .055}) {
        for (double y : {-.04, 0., .04}) {
            for (double z : {-.045, 0., .045}) {
                V3 observer = eye + V3{x, y, z};
                RearCamera camera = RearCamera::fit(observer);
                for (int j = -30; j <= 30; ++j) {
                    for (int i = -64; i <= 64; ++i) {
                        double u = i / 64., v = j / 30.;
                        if (u * u * u * u + v * v * v * v > 1.) {
                            continue;
                        }
                        auto [p, d] = RearCamera::ray(observer, u, v);
                        V3 target = camera.project(d);
                        bounds = std::max({bounds, std::abs(target.x), std::abs(target.y)});
                        for (double depth : {.30, .65, 2.4, 6.6}) {
                            V3 point = p + d * depth;
                            V3 uv = camera.project(point - camera.centre);
                            double pixels =
                                std::hypot((target.x - uv.x) * 144., (target.y - uv.y) * 56.);
                            all.add(pixels);
                            (depth > .7 ? tail : near).add(pixels);
                            V3 best = camera.project(refine(point, observer, camera.centre, 1));
                            refined.add(
                                std::hypot((target.x - best.x) * 144., (target.y - best.y) * 56.));
                            best = camera.project(refine(point, observer, camera.centre, 2));
                            polished.add(
                                std::hypot((target.x - best.x) * 144., (target.y - best.y) * 56.));
                        }
                    }
                }
            }
        }
    }
    auto start = std::chrono::steady_clock::now();
    double sum = 0.;
    for (int i = 0; i < 10000; ++i) {
        sum += RearCamera::fit(eye + north * (.000001 * i)).width;
    }
    double us =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 100.;
    near.show("Pilot");
    tail.show("Tail");
    all.show("Convex lens");
    refined.show("Corrected");
    polished.show("Twice");
    printf("Image bounds ±%.4f · cpu %.3f µs · checkpoint %.6g\n", bounds, us, sum);
    return bounds < 1. && refined.worst < .05 && polished.worst < .00001 ? coneTest() : 1;
}
