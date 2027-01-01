#pragma once
// Dominant gables from public Kartverket surface and terrain windows.
// One metre per cell. Sample centres start 0.5 m from the southwest corner.
#include "space.hpp"
#include "classes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace gable {
constexpr float pi = float(fly::pi);

inline float square(float v) {
    return v * v;
}

struct Vec {
    float x{}, y{};

    Vec operator+(Vec q) const { return {x + q.x, y + q.y}; }

    Vec operator-(Vec q) const { return {x - q.x, y - q.y}; }

    Vec operator*(float v) const { return {x * v, y * v}; }

    float dot(Vec q) const { return x * q.x + y * q.y; }

    Vec perp() const { return {-y, x}; }

    float length() const { return std::sqrt(dot(*this)); }
};

inline Vec axis(float a) {
    return {std::cos(a), std::sin(a)};
}

using fly::village::Use;

struct Point {
    Vec centre;
    int type;
    Use use;
};

struct Samples {
    std::span<const float> terrain, cover;
    int width, height;
    int holdout = -1;

    int cell(int x, int y) const {
        return std::clamp(x, 0, width - 1) + width * std::clamp(y, 0, height - 1);
    }

    float ground(Vec p) const {
        float x = p.x - .5f, y = p.y - .5f;
        int i = int(std::floor(x)), j = int(std::floor(y));
        auto row = [&](int v) {
            return std::lerp(terrain[cell(i, v)], terrain[cell(i + 1, v)], x - i);
        };
        return std::lerp(row(j), row(j + 1), y - j);
    }

    bool held(int x, int y) const { return holdout >= 0 && ((x + 2 * y) % 5) == holdout; }
};

struct Box {
    float angle{};
    Vec u;
    Vec centre;
    float a{}, b{}, peak{}, slope{}; // half-length/half-width, absolute ridge, tan(pitch)

    float eave() const { return peak - slope * b; }

    Vec local(Vec p) const {
        Vec r = p - centre;
        return {r.dot(u), r.dot(u.perp())};
    }

    Vec extents() const {
        float x = std::abs(u.x), y = std::abs(u.y);
        return {a * x + b * y, a * y + b * x};
    }

    float roof(Vec p) const { return peak - std::abs(local(p).y) * slope; }

    template <class F> void walk(const Samples &samples, float padding, F f) const {
        auto d = extents() + Vec{padding, padding};
        int x0 = std::max(0, int(centre.x - d.x));
        int x1 = std::min(samples.width, int(centre.x + d.x) + 1);
        int y0 = std::max(0, int(centre.y - d.y));
        int y1 = std::min(samples.height, int(centre.y + d.y) + 1);
        auto v = u.perp();
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                Vec r = Vec{x + .5f, y + .5f} - centre;
                float d1 = std::abs(r.dot(u));
                float d2 = std::abs(r.dot(v));
                float inside = std::min(a - d1, b - d2);
                if (inside >= -padding) {
                    f(x, y, inside, d2);
                }
            }
        }
    }
};

inline float span(const Box &box, Vec normal) {
    return box.a * std::abs(box.u.dot(normal)) + box.b * std::abs(box.u.perp().dot(normal));
}

inline float gap(const Box &a, const Box &b) {
    auto r = a.centre - b.centre;
    float result = -1e9f;
    for (Vec direction : {a.u, a.u.perp(), b.u, b.u.perp()}) {
        result =
            std::max(result, std::abs(r.dot(direction)) - span(a, direction) - span(b, direction));
    }
    return result;
}

struct Fit {
    Box box;
    float score = -1e9f;
};

struct Solver {
    const Samples &samples;
    Point pin;
    float maxA, maxB;
    float ground;

    Solver(const Samples &s, Point p) : samples(s), pin(p), ground(s.ground(p.centre)) {
        maxA = 14.f;
        maxB = 7.5f;
        switch (pin.use) {
        case Use::home:
            break;
        case Use::barn:
            maxA = 27.f;
            maxB = 14.f;
            break;
        case Use::cabin:
            maxA = 9.f;
            maxB = 5.5f;
            break;
        case Use::store:
            maxA = 12.f;
            maxB = 6.f;
            break;
        case Use::boat:
            maxA = 9.f;
            maxB = 5.f;
            break;
        }
    }

    std::vector<Box> blockers;

    void near(std::span<const Box> other) {
        for (auto &q : other) {
            if ((q.centre - pin.centre).length() < 40.f + q.a + q.b) {
                blockers.push_back(q);
            }
        }
    }

    // Score is the reduction in squared soft occupancy error from adding the
    // building. The roof must be raised above bare earth, close to the observed
    // absolute level and locally coherent. Partial cells have blurred edges.
    float evaluate(Box box, float scale) const {
        if (box.a < 1.6f || box.a > maxA || box.b < 1.25f || box.b > maxB ||
            box.b > box.a * 1.35f || box.slope < .05f || box.slope > 1.15f) {
            return -1e9f;
        }
        float z = samples.ground(box.centre);
        float wall = box.eave() - z;
        if (wall < .9f || wall > 12.f || box.peak - z > 16.f) {
            return -1e9f;
        }
        auto at = box.local(pin.centre);
        float spill = std::max(std::abs(at.x) - box.a, std::abs(at.y) - box.b);
        if (spill > 2.5f) {
            return -1e9f;
        }
        float penalty = (square(at.x) + square(at.y)) * .34f +
                        4 * square(std::max(spill + .75f, 0.f)) +
                        4 * square(std::max(1.95f - wall, 0.f)) + 9 * square(box.slope - .56f);
        // Jointly enforce non-overlap with neighbours and the road envelopes.
        for (auto &q : blockers) {
            float overlap = .13f - gap(q, box);
            if (overlap > 0) {
                penalty += overlap * (18.f + 8.f * overlap);
            }
        }
        float gain = 0;
        box.walk(samples, .75f, [&](int x, int y, float inside, float cross) {
            if (samples.held(x, y)) {
                return;
            }
            int k = x + y * samples.width;
            float mid = box.peak - cross * box.slope;
            float cover = samples.cover[k];
            float residual = samples.terrain[k] + cover - mid;
            float p = std::min(1.f, .5f + inside * (1.f / 1.5f));
            float q = std::clamp(cover - .75f, 0.f, 1.f);
            float sigma = scale + .16f * box.slope;
            float fit = q * square(sigma) / (square(sigma) + square(residual));
            gain += p * (2 * fit - p);
        });
        return gain - penalty * (samples.holdout < 0 ? 1.f : .8f);
    }

    float trace(Vec u, float limit) const {
        int gap = 0;
        float last = 0;
        for (float t = 0; t < limit; t += .5f) {
            Vec p = pin.centre + u * t;
            int x = int(p.x), y = int(p.y);
            if (x < 0 || y < 0 || x >= samples.width || y >= samples.height) {
                break;
            }
            if (samples.held(x, y)) {
                continue;
            }
            int k = x + y * samples.width;
            if (samples.cover[k] > 1.45f &&
                samples.terrain[k] + samples.cover[k] - ground < 15.f) {
                last = t;
                gap = 0;
            } else if (++gap > 2 && t > 1.5f) {
                break;
            }
        }
        return last + .25f;
    }

    Box seed(float angle) const {
        Vec u = axis(angle), v = u.perp();
        float left = trace(u * (-1), maxA * 1.4f), right = trace(u, maxA * 1.4f);
        float bottom = trace(v * (-1), maxB * 1.4f), top = trace(v, maxB * 1.4f);
        float a = std::clamp(.5f * (left + right), 2.6f, maxA),
              b = std::clamp(.5f * (bottom + top), 1.85f, maxB);
        Vec centre = pin.centre + u * std::clamp(.5f * (right - left), -3.f, 3.f) +
                     v * std::clamp(.5f * (top - bottom), -2.f, 2.f);
        b = std::min(b, a * 1.2f);
        float slope = pin.use == Use::barn ? .45f : .55f;
        Box box{angle, u, centre, a, b, 0, slope};
        float values[256];
        int n = 0;
        box.walk(samples, -.1f, [&](int x, int y, float, float cross) {
            int k = x + y * samples.width;
            if (samples.held(x, y) || n == 256 || samples.cover[k] < 1.4f) {
                return;
            }
            Vec delta = Vec{x + .5f, y + .5f} - pin.centre;
            if (delta.dot(delta) > 50) {
                return;
            }
            values[n++] = samples.cover[k] + samples.terrain[k] + slope * cross;
        });
        float z = samples.ground(centre);
        auto m = values + n / 2;
        if (n) {
            std::nth_element(values, m, values + n);
        }
        box.peak = z + std::clamp((n ? *m - z : 4.f), 2.1f + b * slope, 11.f);
        return box;
    }

    void climb(Fit &best, float step, float scale, int budget) const {
        best.score = evaluate(best.box, scale);
        for (int j = 0; j < budget; ++j) {
            float initial = best.score;
            auto tryBox = [&](Box b) {
                float score = evaluate(b, scale);
                if (score > best.score + .0001f) {
                    best = {b, score};
                }
            };
            for (int dir : {1, -1}) {
                float d = step * dir;
                Box b = best.box;
                b.peak += d * .6f;
                tryBox(b);
                b = best.box;
                float ds = .9f * d / (2 + b.b);
                b.slope += ds;
                b.peak += ds * b.b * .45f;
                tryBox(b);
                b = best.box;
                b.angle += .8f * d / b.a;
                b.u = axis(b.angle);
                tryBox(b);
                b = best.box;
                b.centre = b.centre + b.u.perp() * (d * .75f);
                tryBox(b);
                for (float s : {1.f, -1.f}) {
                    b = best.box;
                    b.centre = b.centre + b.u * (s * d * .5f);
                    b.a += d * .5f;
                    tryBox(b);
                    b = best.box;
                    b.centre = b.centre + b.u.perp() * (s * d * .5f);
                    b.b += d * .5f;
                    tryBox(b);
                }
                b = best.box;
                b.b += d * .5f;
                tryBox(b);
            }
            if (initial == best.score) {
                break;
            }
        }
    }

    Fit solve() const {
        std::array<Fit, 12> trials;
        for (int i = 0; i < 12; ++i) {
            Fit test{seed(pi * i / 12)};
            climb(test, 1.f, 1.15f, 3);
            trials[i] = test;
        }
        std::sort(trials.begin(), trials.end(), [](auto &a, auto &b) { return a.score > b.score; });
        Fit result;
        for (int i = 0; i < 3; ++i) {
            Fit guess = trials[i];
            climb(guess, .65f, .85f, 5);
            climb(guess, .325f, .77f, 4);
            climb(guess, .15f, .72f, 4);
            climb(guess, .075f, .72f, 3);
            if (guess.score > result.score) {
                result = guess;
            }
        }
        return result;
    }
};

struct Evidence {
    int interior = 0, accurate = 0, supported = 0;
    float sum{}, squareSum{};

    void add(float err, float height) {
        ++interior;
        supported += height > 1.4f;
        accurate += height > 1.4f && std::abs(err) < .65f;
        sum += std::abs(err);
        squareSum += square(err);
    }

    float ratio() const { return float(accurate) / std::max(interior, 1); }

    float fraction() const { return float(supported) / std::max(interior, 1); }

    float rms() const { return std::sqrt(squareSum / std::max(interior, 1)); }

    void measure(const Samples &samples, const Box &box, bool held) {
        box.walk(samples, -.68f, [&](int x, int y, float, float cross) {
            if (samples.held(x, y) != held) {
                return;
            }
            int k = x + y * samples.width;
            float h = samples.cover[k];
            add(samples.terrain[k] + h - box.peak + cross * box.slope, h);
        });
    }
};

inline bool accept(const Fit &fit, const Evidence &q, Use use, float ground) {
    auto &b = fit.box;
    if ((use == Use::cabin || use == Use::boat) && b.eave() - ground > 5.1f) {
        return false;
    }
    if ((use != Use::boat && b.a > 4 * b.b) || b.peak - ground > std::min(b.b * 3.2f, b.a * 3.f)) {
        return false;
    }
    return fit.score > std::max(2.f, .18f * 4 * b.a * b.b) && q.fraction() > .79f &&
           q.ratio() > .52f && q.interior >= 6;
}
} // namespace gable
