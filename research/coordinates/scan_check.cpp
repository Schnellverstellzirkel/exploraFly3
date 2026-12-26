#include "scan.hpp"
#include <array>
#include <cfenv>
#include <cstdio>
#include <cstring>
#include <random>

using namespace points;
using namespace points::layers;

namespace {
using std::size_t;
using std::uint64_t;
constexpr uint32_t blocks = nx * ny * nz;
constexpr size_t capacity = 4096, max_count = 2 * capacity + 17;
std::mt19937_64 random_bits(0xc0419751);

void check_blocks() {
    using namespace scan::detail;
    static_assert(nx % 8 == 0);
    const auto lane = _mm512_setr_pd(0, 1, 2, 3, 4, 5, 6, 7);
    for (int64_t row = 0; row < ny * nz; ++row) {
        const auto expected_yz = splat(double(row - row_bias));
        const auto expected_z = splat(double(row / ny - nz / 2));
        for (int64_t k = 0; k < nx; k += 8) {
            const auto v = splat(double(row * nx + k)) + lane;
            const auto yz = quotient<nx, row_bias>(v);
            const auto z = quotient<nx * ny, nz / 2>(v);
            if (_mm512_cmpneq_pd_mask(yz, expected_yz) || _mm512_cmpneq_pd_mask(z, expected_z)) {
                throw std::runtime_error("block quotient");
            }
        }
    }
    std::printf("Both quotients exact for all %u valid block IDs\n", blocks);
}

struct Data {
    alignas(64) uint32_t addr[3 * max_count];
    alignas(64) double world[3 * max_count];
    size_t tested = 0;

    template <class T> void compare(size_t count, Point ref) {
        alignas(64) T expected[3 * max_count + 1], result[3 * max_count + 1];
        for (size_t i = 0; i < count; ++i) {
            const auto d = scan::get(world, count, i) - ref;
            scan::put(expected, count, i, d.x, d.y, d.z);
        }
        auto check = [&](auto fn, const auto *in) {
            std::memset(result, 0xff, (3 * count + 1) * sizeof(T));
            result[3 * count] = T(13);
            fn(in, result, count, ref);
            if (result[3 * count] != T(13) ||
                std::memcmp(result, expected, 3 * count * sizeof(T))) {
                throw std::runtime_error("unequal output or end guard overwritten");
            }
        };
        check(scan::packed<false, T>, addr);
        check(scan::packed<true, T>, addr);
        check(scan::doubles<false, T>, world);
        check(scan::doubles<true, T>, world);
    }

    template <class Make> void run(size_t count, Point ref, Make make) {
        for (size_t i = 0; i < count; ++i) {
            const auto v = make(i);
            scan::put(addr, count, i, v.block, v.lo, v.hi);
            const auto p = restore(v);
            scan::put(world, count, i, p.x, p.y, p.z);
        }
        compare<float>(count, ref);
        compare<double>(count, ref);
        tested += count;
    }
};

Point random_point() {
    auto real = []() { return double(random_bits() >> 11) * 0x1p-52 - 1; };
    return {real() * limit.x, real() * limit.y, real() * limit.z};
}

Address random_address(uint32_t id) {
    return {id, uint32_t(random_bits()), uint32_t(random_bits())};
}

void check_readers() {
    Data d;
    const auto center = store({0, 0, 0}).block;
    const auto one_block = [&](size_t i) { return random_address(center + uint32_t(i / 64)); };
    const auto mixed = [](size_t) { return random_address(uint32_t(random_bits() % blocks)); };
    for (size_t n = 0; n <= 3 * scan::width + 1; ++n) {
        d.run(n, random_point(), mixed);
        d.run(n, random_point(), one_block);
    }
    for (size_t lane = 0; lane < scan::width; ++lane) {
        // A sparse outlier in the middle of a sequence of uniform tiles.
        d.run(103, {.1, -.2, 0.3},
              [&](size_t i) { return i == 32 + lane ? random_address(center + 5) : one_block(i); });
    }
    const Point bottom{-limit.x, -limit.y, -limit.z};
    const auto tiny = std::numeric_limits<double>::denorm_min();
    const std::array refs{Point{},       Point{-0., -0., -0.},  limit,
                          bottom,        Point{tiny, -tiny, 0}, Point{0.1, 0.7, -0.1},
                          random_point()};
    for (auto ref : refs) {
        for (auto id : {0u, blocks - 1, center, center - 1, center + 1}) {
            d.run(529, ref, [&](size_t i) {
                return i % 4 == 0   ? Address{id, 0, 0}
                       : i % 4 == 1 ? Address{id, ~0u, ~0u}
                                    : random_address(id);
            });
        }
        d.run(capacity, ref, [&](size_t i) {
            const auto coord = [&](size_t j, double v) {
                switch (j % 5) {
                case 0:
                    return v;
                case 1:
                    return -v;
                case 2:
                    return std::nextafter(v, 0.);
                case 3:
                    return std::nextafter(-v, 0.);
                default:
                    return 0.;
                }
            };
            return store({coord(i, limit.x), coord(i / 5, limit.y), coord(i / 25, limit.z)});
        });
        d.run(capacity, ref,
              [&](size_t i) { return i % 2 == 0 ? store(ref) : store(random_point()); });
    }
    // A real failure of moving the subtraction before the local term.
    // The last X on the block left of zero nearly cancels the origin.
    const auto left = pack_address({-1, 0, 0});
    const auto x0 = position(site(block_origin(left.block))).x;
    const auto dx = double(2 * (xy_count - 1) * a) * unit;
    if (scan::detail::subtract_exactly(x0, 0.1) || (x0 - 0.1) + dx == restore(left).x - 0.1) {
        throw std::runtime_error("missing inexact base case");
    }
    d.run(48, {.1, 0, 0}, [&](size_t) { return left; });
    const auto local = store({100000, -200000, 12000}).block;
    const auto origin = position(site(block_origin(local)));
    constexpr auto step = scan::detail::origin_step;
    const auto same = [&](size_t) { return random_address(local); };
    for (double distance :
         {-2048 - step, -2048., -2048 + step, 0., 2048. - step, 2048., 2048. + step}) {
        const auto ref = origin + Point{distance, -distance, distance};
        d.run(1001, ref, same);
        d.run(1001, {std::nextafter(ref.x, 0.), ref.y, ref.z}, same);
    }
    for (size_t n :
         {capacity - 1, capacity, capacity + 1, capacity + 15, capacity + 16, max_count}) {
        d.run(n, origin, [&](size_t i) {
            if (i == 66 || i == capacity - 1) {
                return random_address(0);
            }
            if (i >= capacity + 256 && i < 2 * capacity) {
                return random_address(local + 20);
            }
            return same(i);
        });
    }
    // Sweep each payload field over every possible value. The fields are
    // correlated here, so also try independent random words and real inputs.
    for (uint32_t k = 0; k < z_count; k += capacity) {
        const auto make = [&](size_t i, uint32_t id) {
            const auto z = k + i;
            const auto x = (z * 65537) & (xy_count - 1), y = (z * 19) & (xy_count - 1);
            const auto bits = x | (y << 21) | (z << 42);
            return Address{id, uint32_t(bits), uint32_t(bits >> 32)};
        };
        d.run(capacity, random_point(),
              [&](size_t i) { return make(i, uint32_t(random_bits() % blocks)); });
        d.run(capacity, {100000, -200000, 12000}, [&](size_t i) { return make(i, local); });
        d.run(capacity, {100000.1, -200000.09, 12000.3}, [&](size_t i) { return make(i, local); });
    }
    for (size_t j = 0; j < 256; ++j) {
        d.run(capacity, random_point(), mixed);
        d.run(capacity, random_point(), one_block);
        d.run(capacity, random_point(), [](size_t) { return store(random_point()); });
    }
    std::printf(
        "%zu point/reference pairs, bitwise match for f32 and f64 with both store policies\n",
        d.tested);
}
} // namespace

int main() {
    if (std::fegetround() != FE_TONEAREST) {
        throw std::runtime_error("rounding mode");
    }
    check_readers();
    check_blocks();
}
