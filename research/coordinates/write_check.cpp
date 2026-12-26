#include "write.hpp"
#include <array>
#include <cstdio>
#include <cfenv>
#include <random>

using namespace points;
using namespace points::layers;

namespace {
using std::size_t;

struct Probe {
    static constexpr size_t capacity = 4096;
    alignas(64) double input[3 * capacity];
    alignas(64) uint32_t output[3 * capacity + 1];
    size_t pairs = 0;

    template <class Next> void run(size_t n, Next next) {
        for (size_t i = 0; i < n; ++i) {
            auto p = next(i);
            scan::put(input, n, i, p.x, p.y, p.z);
        }
        output[3 * n] = 1234567;
        writing::encode(input, output, n);
        if (output[3 * n] != 1234567) {
            throw std::runtime_error("wrote past output");
        }
        for (size_t i = 0; i < n; ++i) {
            const auto p = scan::get(input, n, i);
            const auto expected = store(p);
            const auto [block, lo, hi] = scan::get(output, n, i);
            if (block != expected.block || lo != expected.lo || hi != expected.hi) {
                std::fprintf(stderr, "failed at %.17g %.17g %.17g\n", p.x, p.y, p.z);
                throw std::runtime_error("wrong address");
            }
        }
        pairs += n;
    }

    void invalid() {
        for (double bad :
             {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
              -std::numeric_limits<double>::infinity(), 500001., -500001.}) {
            for (size_t j = 0; j < 3 * 31; j++) {
                std::fill_n(input, 3 * 31, 0.);
                input[j] = bad;
                try {
                    writing::encode(input, output, 31);
                } catch (const std::out_of_range &) {
                    continue;
                }
                throw std::runtime_error("accepted invalid input");
            }
        }
    }
};
} // namespace

int main() {
    if (std::fegetround() != FE_TONEAREST) {
        throw std::runtime_error("rounding mode");
    }
    Probe d;
    d.invalid();
    std::mt19937_64 rnd(0xfaa1);
    auto uniform = [&]() { return double(rnd() >> 11) * 0x1p-52 - 1; };
    const auto random_point = [&](size_t) {
        return Point{uniform() * limit.x, uniform() * limit.y, uniform() * limit.z};
    };
    for (size_t n = 0; n < 65; ++n) {
        d.run(n, random_point);
    }
    for (int pass = 0; pass < 512; pass++) {
        d.run(Probe::capacity, random_point);
    }
    // Cell seams, biased quotient boundaries and every integer remainder
    // of each coordinate, with complementary high/low cell numbers.
    for (size_t k = 0; k < 4 * b; k += Probe::capacity) {
        d.run(Probe::capacity, [&](size_t i) {
            auto axis = [&](int64_t h, int64_t upper) {
                const auto t = int64_t(rnd() % uint64_t(upper / (2 * h) - 1)) * (2 * h) +
                               int64_t((k + i) % uint64_t(2 * h));
                return double(t) * unit * (rnd() % 2 == 0 ? 1 : -1);
            };
            return Point{axis(a, edge), axis(2 * b, edge), axis(c, top)};
        });
    }
    // Adversarial half ticks, exact integer midpoints, and corners.
    for (int pass = 0; pass < 192; ++pass) {
        d.run(Probe::capacity, [&](size_t) {
            auto axis = [&](int64_t h, int64_t upper) {
                const int64_t n = upper / h;
                const auto cells =
                    std::array<int64_t, 5>{0, 1, n - 1, n, int64_t(rnd() % uint64_t(n))};
                const auto start = rnd() % 6;
                const auto q = start == 5 ? upper : cells[start] * h;
                const auto offsets =
                    std::array<double, 11>{0, .5, -.5, 1, -1, 12, -12, 24, -24, 48, -48};
                auto v = (double(q) + offsets[rnd() % offsets.size()]) * unit;
                if (rnd() % 2) {
                    v = std::nextafter(v, rnd() % 2 ? 1.e6 : -1.e6);
                }
                return std::min(std::abs(v), double(upper) * unit) * (rnd() % 2 ? -1 : 1);
            };
            return Point{axis(a, edge), axis(2 * b, edge), axis(c, top)};
        });
    }
    // Values within two ticks of the bisector between row parities.
    for (int pass = 0; pass < 128; ++pass) {
        d.run(Probe::capacity, [&](size_t) {
            const int64_t x = int64_t(rnd() % a);
            const int64_t y = (a * a + 4 * b * b - 2 * a * x) / (4 * b) + int64_t(rnd() % 5) - 2;
            auto at = [&](int64_t h, int64_t offset) {
                auto index = int64_t(rnd() % uint64_t(edge / (2 * h) - 1));
                return double(index * (2 * h) + offset) * unit * (rnd() % 2 ? -1 : 1);
            };
            return Point{at(a, x), at(2 * b, y), uniform() * limit.z};
        });
    }
    std::printf("%zu identical scalar and vector addresses, invalid inputs rejected\n", d.pairs);
}
