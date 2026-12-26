#include "data.hpp"
#include <bit>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
using namespace fixture;

namespace {
size_t total = 0;

void require(bool condition, const char *why) {
    if (!condition) {
        throw std::runtime_error(why);
    }
}

template <class T> bool equal(T a, T b) {
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}

struct Error {
    size_t items{}, onScreen{}, different{};
    double relative{}, pixels{}, pixelSum2{};

    void add(V3 q, V3 p, const Camera &c, V3 offset) {
        ++items;
        const double size = fly::length(offset);
        const double absolute = fly::length(q - p);
        require(absolute <= size * 2e-6 + 1e-36, "display error");
        relative = std::max(relative, size > 1e-25 ? absolute / size : 0.);
        different += absolute > 0;
        const double focal = 1080 / std::tan(c.verticalFov / 2);
        if (p.y >= c.nearPlane && std::abs(p.x) * focal <= 1920 * p.y &&
            std::abs(p.z) * focal <= 1080 * p.y) {
            ++onScreen;
            const auto x = focal * (q.x / q.y - p.x / p.y);
            const auto z = focal * (q.z / q.y - p.z / p.y);
            const auto r2 = x * x + z * z;
            pixels = std::max(pixels, std::sqrt(r2));
            pixelSum2 += r2;
        }
    }

    void print(const char *label) const {
        std::printf("%s: %zu points, %zu arithmetic changes, max %.4g of length; "
                    "%zu in frame, max %.8g px, rms %.8g px\n",
                    label, items, different, relative, onScreen, pixels,
                    std::sqrt(pixelSum2 / std::max(size_t(1), onScreen)));
    }
};

Error exactFloat, display, offsetError;

template <class T, Space S, bool stream = false, bool fast = false>
void check(const Data &d, const Camera &c) {
    const auto size = 3 * d.n;
    auto reference = buffer<T>(size), packets = buffer<T>(size), shared = buffer<T>(size);
    scan<S, stream>(c, d.xyz.get(), reference.get(), d.n);
    if constexpr (S != Space::vector) {
        scan<S, stream>(c, d.words.get(), packets.get(), d.n);
        require(!std::memcmp(reference.get(), packets.get(), size * sizeof(T)),
                "scattered packets differ");
        grouped<S, fast, stream>(c, d.groups, d.payload.get(), shared.get());
    }
    const Pivot pivot(c.eye);
    const Folded fold(c, pivot);
    d.visit([&](size_t i, size_t j, size_t t, Address a) {
        const auto p = local::restore(a);
        const auto v = S == Space::vector ? V3{p.x, p.y, p.z} : p - c.eye;
        const auto exact = convert<S>(c, v);
        const size_t k = i + j, first = k / lanes * lanes, u = std::min(lanes, d.n - first);
        const auto *r = reference.get() + 3 * first + k % lanes;
        require(equal(r[0], T(exact.x)) && equal(r[u], T(exact.y)) && equal(r[2 * u], T(exact.z)),
                "world reader differs from scalar reference");
        if constexpr (S != Space::vector) {
            const auto *q = shared.get() + 3 * i + j;
            V3 expected = exact;
            if constexpr (fast) {
                const auto f = start(a.block);
                if (interior(f)) {
                    expected = fold.display<S>(pivot, pivot.base(f), low(a));
                }
            }
            require(equal(q[0], T(expected.x)) && equal(q[t], T(expected.y)) &&
                        equal(q[2 * t], T(expected.z)),
                    "grouped packets differ from scalar reference");
            if constexpr (std::is_same_v<T, float> && !stream) {
                const V3 result{q[0], q[t], q[2 * t]};
                if constexpr (S == Space::view) {
                    (fast ? display : exactFloat).add(result, exact, c, v);
                } else if constexpr (fast) {
                    offsetError.add(rotate(c.axes, result), rotate(c.axes, exact), c, v);
                }
            }
        }
    });
}

void all(const Data &d, const Camera &c, bool aligned) {
    check<double, Space::offset>(d, c);
    check<float, Space::offset>(d, c);
    check<float, Space::offset, false, true>(d, c);
    check<double, Space::view>(d, c);
    check<float, Space::view>(d, c);
    check<float, Space::view, false, true>(d, c);
    check<double, Space::vector>(d, c);
    if (aligned) {
        check<double, Space::offset, true>(d, c);
        check<float, Space::offset, true>(d, c);
        check<float, Space::view, true>(d, c);
        check<float, Space::view, true, true>(d, c);
    }
    total += d.n;
}

// Exercise snapping across binary exponents, subnormals, cell midpoints
// and neighbours of ties that round onto a half-integer on division.
void pivots() {
    std::mt19937_64 rnd(0x356d9);
    for (auto [s, limit] : {std::pair{pitch.x, points::limit.x},
                            {pitch.y, points::limit.y},
                            {pitch.z, points::limit.z}}) {
        auto checkAxis = [&](double v) {
            if (std::abs(v) > limit) {
                return;
            }
            const auto a = nearest(v, s);
            require(std::abs(a.remainder) <= s / 2, "pivot not nearest");
            for (int d : {-1, 0, 1}) {
                const auto w = (double(a.index) + d) * s;
                require(equal(std::fma(double(d), s, a.remainder), w - v), "inexact residual");
            }
        };
        auto neighbours = [&](double v) {
            for (double t : {std::nextafter(v, -INFINITY), v, std::nextafter(v, INFINITY)}) {
                checkAxis(t);
                checkAxis(-t);
            }
        };
        for (int i = -1074; i <= 19; ++i) {
            neighbours(std::ldexp(1., i));
        }
        for (size_t i = 0; i < 100000; ++i) {
            const auto k = double(rnd() % uint64_t(limit / s));
            neighbours((k + .5) * s);
            neighbours(k * s);
        }
    }
}

void irregular() {
    std::mt19937_64 rnd(0x731ae);
    Data d(4096);
    for (auto eye : {high, lowEye, Point{}, Point{.1, -.2, .3}, Point{0x1p-130, -0x1p-60, 0x1p-100},
                     Point{500000, 500000, 31250}, Point{-500000, -500000, -31250}}) {
        d.groups.clear();
        d.n = 0;
        const auto a = grid::store({eye.x, eye.y, eye.z});
        for (size_t k = 0; k < 64; ++k) {
            const auto id = k % 3 == 0 ? 0u : (k % 3 == 1 ? blockCount - 1 : a.block);
            d.append(id, k, [&](size_t j) {
                switch (j % 5) {
                case 0:
                    return Address{id, 0, 0};
                case 1:
                    return Address{id, ~0u, ~0u};
                case 2:
                    return Address{id, a.lo, a.hi};
                default:
                    return Address{id, uint32_t(rnd()), uint32_t(rnd())};
                }
            });
        }
        d.append(a.block, 3, [&](size_t) { return a; });
        d.pack();
        all(d, camera(eye), false);
    }
}

// Exhaust every value of each 21/21/22-bit field in the same 2^22 sweep.
void fields() {
    Data d(65536);
    const auto id = grid::store({high.x, high.y, high.z}).block;
    for (uint32_t k = 0; k < 1u << 22; k += 65536) {
        d.groups.clear();
        d.n = 0;
        d.append(id, 65536, [&](size_t j) {
            constexpr auto mask = (1u << 21) - 1;
            const uint64_t v = k + j;
            const uint64_t bits = ((v * 1553) & mask) | (((v * 8111) & mask) << 21) | (v << 42);
            return Address{id, uint32_t(bits), uint32_t(bits >> 32)};
        });
        d.pack();
        check<double, Space::view>(d, camera(high));
        check<float, Space::view>(d, camera(high));
        check<float, Space::offset>(d, camera(high));
        check<float, Space::offset, false, true>(d, camera(high));
        check<float, Space::view, false, true>(d, camera(high));
        total += d.n;
    }
}

void phases() {
    std::mt19937_64 rnd(0x251bef);
    auto axis = [](double s, double r, int k) {
        const auto expected = float(std::fma(double(k), s, r));
        const auto optimized = std::fma(float(k), float(s), float(r));
        return equal(optimized, expected);
    };
    for (auto eye : {high, lowEye}) {
        const auto r = Pivot(eye).remainder;
        require(Pivot(eye).floatPhase(), "failed to certify test eye");
        for (auto [s, d] : {std::pair{pitch.x, r.x}, {pitch.y, r.y}, {pitch.z, r.z}}) {
            size_t mismatch = 0;
            for (int k = -(1 << 24); k <= 1 << 24; ++k) {
                mismatch += !axis(s, d, k);
            }
            require(!mismatch, "certification failed for near integer");
        }
    }
    size_t accepted = 0, passed = 0;
    for (size_t sample = 0; sample < 100000; ++sample) {
        auto point = [&](double scale) { return (double(rnd() >> 11) * 0x1p-52 - 1) * scale; };
        const Point eye{point(64000), point(64000), point(4000)};
        const Pivot p(eye);
        passed += p.floatPhase();
        for (auto [s, d] : {std::pair{pitch.x, p.remainder.x},
                            {pitch.y, p.remainder.y},
                            {pitch.z, p.remainder.z}}) {
            if (!Pivot::certified(d, s)) {
                continue;
            }
            ++accepted;
            for (int k = -19; k <= 19; ++k) {
                require(axis(s, d, k), "certification failed near zero");
            }
            for (int j = 0; j < 50; ++j) {
                const int k = int(rnd() % ((1 << 25) + 1)) - (1 << 24);
                require(axis(s, d, k), "certification failed at range");
            }
        }
    }
    std::printf("phase eligibility %zu/300000 axes, %zu/100000 eyes\n", accepted, passed);
}

void close() {
    Data d(1024);
    std::mt19937_64 rnd(0x2a12);
    for (size_t k = 0; k < 256; ++k) {
        const auto id = uint32_t(rnd() % blockCount);
        const Address a{id, uint32_t(rnd()), uint32_t(rnd())};
        const auto p = local::restore(a);
        const double dist = std::ldexp(1., int(k % 64) - 52);
        Camera c = camera(p + V3{dist, -dist, dist});
        c.eye.x = std::min(500000., c.eye.x);
        c.eye.y = std::max(-500000., c.eye.y);
        c.eye.z = std::min(31250., c.eye.z);
        c.axes = fly::orientation(k * .117, k * .903, k * .274);
        d.n = 0;
        d.groups.clear();
        d.append(id, 1023, [&](size_t j) {
            if (j % 7 == 0) {
                return a;
            }
            return Address{id, a.lo ^ (uint32_t(rnd()) & 255),
                           a.hi ^ ((uint32_t(rnd()) & 255) << 10)};
        });
        d.pack();
        all(d, c, true);
    }
}
} // namespace

int main() {
    pivots();
    phases();
    irregular();
    fields();
    close();
    Data d(262160);
    for (auto eye : {high, lowEye, Point{100000, -200000, 12000}}) {
        const Pivot phase(eye);
        std::printf("eye %.8f %.8f %.8f, exact phase %d\n", eye.x, eye.y, eye.z,
                    phase.floatPhase());
        for (auto distribution : {Distribution::nearby, Distribution::distant}) {
            randomData(d, 262153, 256, eye, distribution);
            all(d, camera(eye), true);
        }
    }
    std::printf("%zu points checked\n", total);
    exactFloat.print("double to float camera");
    display.print("folded camera");
    offsetError.print("fast offsets");
}
