#include "cockpit_faces.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cmath>
#include <random>
using namespace fly::wyvern;

namespace {
struct Point {
    float x, y;

    Point operator+(Point b) const { return {x + b.x, y + b.y}; }

    Point operator-(Point b) const { return {x - b.x, y - b.y}; }

    Point operator*(float f) const { return {x * f, y * f}; }

    float norm() const { return std::hypot(x, y); }
};

struct Filter {
    const Faces &faces;
    std::array<int, 6> offset{};

    Filter(const Faces &source) : faces(source) {
        for (int i = 1; i < 6; ++i) {
            offset[i] = offset[i - 1] + (Faces::width >> (i - 1)) * (Faces::height >> (i - 1));
        }
    }

    float point(int channel, int x, int y, int lod) const {
        x = std::clamp(x, 0, (Faces::width >> lod) - 1);
        y = std::clamp(y, 0, (Faces::height >> lod) - 1);
        int i = offset[lod] + x + y * (Faces::width >> lod);
        auto p = &faces.atlas[4 * i + channel];
        return (p[0] + .39f * p[1]) / 255.f;
    }

    // Reference: integrate a displaced, rotated, anisotropic pixel over
    // level zero texel cells. No bilinear reconstruction in the oracle.
    float expected(int channel, Point p, Point dx, Point dy) const {
        constexpr int N = 24;
        float sum = 0.;
        for (int j = 0; j < N; ++j) {
            for (int i = 0; i < N; ++i) {
                auto q = p + dx * ((i + .5f) / N - .5f) + dy * ((j + .5f) / N - .5f);
                sum += point(channel, int(q.x), int(q.y), 0);
            }
        }
        return sum / (N * N);
    }

    float linear(int channel, Point p, int lod) const {
        Point q = p * (1.f / (1 << lod)) - Point{.5f, .5f};
        int x = int(std::floor(q.x)), y = int(std::floor(q.y));
        float a = point(channel, x, y, lod), b = point(channel, x + 1, y, lod);
        float c = point(channel, x, y + 1, lod), d = point(channel, x + 1, y + 1, lod);
        a += (b - a) * (q.x - x);
        c += (d - c) * (q.x - x);
        return a + (c - a) * (q.y - y);
    }

    float sample(int channel, Point p, float width) const {
        float lambda = std::max(0.f, std::log2(width));
        int lo = int(lambda);
        float a = linear(channel, p, lo), b = linear(channel, p, lo + 1);
        return a + (b - a) * (lambda - lo);
    }
};

struct Score {
    double sum{}, err{}, motion{}, bias{};

    void add(float d, float other) {
        sum += d * d;
        bias += d;
        err += std::abs(d);
        motion += (other - d) * (other - d);
    }

    void report(const char *name, int n) const {
        printf("%s,%i,%.8f,%.8f,%.8f,%.8f\n", name, n, std::sqrt(sum / n), err / n, bias / n,
               std::sqrt(motion / n));
    }
};
} // namespace

int main() {
    Lettering type;
    Faces atlas(type);
    Filter source(atlas);
    std::mt19937 rnd(3182991u);
    auto random = [&]() { return float(rnd() >> 8) * 0x1p-24f; };
    puts("kernel,n,rms,mae,bias,motionRms");
    for (int pose : {0, 1, 2}) {
        constexpr int n = 24576;
        constexpr float reductions[] = {1.f, .9f, .8f, .7f, .6f, .5f, .4f};
        Score results[7][3];
        Score adaptive[3];
        for (int i = 0; i < n; ++i) {
            unsigned face = rnd() % 22u;
            int side = face < 8 ? 256 : 128, channel = face < 8 ? 0 : 2,
                index = face < 8 ? face : face - 8;
            Point origin{float(index % (1024 / side) * side) + side * .5f,
                         float(index / (1024 / side) * side) + side * .5f};
            float angle = random() * 6.283185f;
            Point p = origin + Point{std::cos(angle), std::sin(angle)} *
                                   (std::sqrt(random()) * side * .424f);
            float phi = random() * 6.283185f, major = std::exp2(.12f + random() * 2.75f);
            float minor = major * (pose ? .4f + random() * .56f : 1.);
            Point dx = Point{std::cos(phi), std::sin(phi)} * major;
            Point dy = Point{-std::sin(phi), std::cos(phi)} * minor;
            Point axis = dx;
            if (pose == 2) {
                float spin = random() * 6.283185f, c = std::cos(spin), s = std::sin(spin);
                Point a = dx;
                dx = dx * c + dy * s;
                dy = dy * c - a * s;
            }
            Point q = p + dx * .32f + dy * .16f;
            float truth = source.expected(channel, p, dx, dy),
                  next = source.expected(channel, q, dx, dy);
            auto production = [&](Point pt, float a, float b, Point dir, bool areaMatched) {
                float t = std::clamp((1.f - b * b / (a * a) - .03f) / .32f, 0.f, 1.f);
                t = t * t * (3 - 2 * t);
                float width =
                    std::sqrt(std::lerp(.49f * a * a, .390625f * std::max(.25f * a * a, b * b), t));
                float separation = .25f * t;
                if (areaMatched) {
                    // Match the excess axial variance, (a²−b²)/12,
                    // subject to a 2:1 bound on sampled anisotropy.
                    float k = std::max(.25f, b * b / (a * a));
                    separation = std::sqrt(std::max(0.f, (1.f - k) / 12.f));
                    width = .661f * std::sqrt(k) * a;
                }
                return .5f * (source.sample(channel, pt + dir * separation, width) +
                              source.sample(channel, pt - dir * separation, width));
            };
            for (int k = 0; k < 3; ++k) {
                float a = k ? major : std::max(dx.norm(), dy.norm());
                float b = k ? minor : std::min(dx.norm(), dy.norm());
                Point dir = k ? axis : dx.norm() > dy.norm() ? dx : dy;
                adaptive[k].add(production(p, a, b, dir, k == 2) - truth,
                                production(q, a, b, dir, k == 2) - next);
            }
            for (int j = 0; j < 7; ++j) {
                auto sample = [&](Point pt, int kind) {
                    float f = reductions[j];
                    float a = std::max(dx.norm(), dy.norm()), b = std::min(dx.norm(), dy.norm());
                    Point longAxis = dx.norm() > dy.norm() ? dx : dy;
                    if (kind == 0) {
                        return source.sample(channel, pt, f * a);
                    }
                    if (kind == 1) {
                        return source.sample(channel, pt, f * std::sqrt(major * minor));
                    }
                    float width = f * std::max(.5f * a, b);
                    return .5f * (source.sample(channel, pt + longAxis * .25f, width) +
                                  source.sample(channel, pt - longAxis * .25f, width));
                };
                for (int kind = 0; kind < 3; ++kind) {
                    results[j][kind].add(sample(p, kind) - truth, sample(q, kind) - next);
                }
            }
        }
        printf("%s\n", pose == 0 ? "orthogonal" : pose == 1 ? "oblique" : "rolled");
        adaptive[0].report("current", n);
        adaptive[1].report("principal", n);
        adaptive[2].report("variance", n);
        for (int j = 0; j < 7; ++j) {
            for (int k = 0; k < 3; ++k) {
                char name[40];
                std::snprintf(name, sizeof(name), "%s-%.1f",
                              k == 0   ? "major"
                              : k == 1 ? "area"
                                       : "split",
                              reductions[j]);
                results[j][k].report(name, n);
            }
        }
    }
}
