#pragma once
#include "scan.hpp"
#include <vector>
#include <memory>
#include <cstdlib>
#include <random>

// Test fixtures. Input arrays have identical point order for every reader.
namespace fixture {
using namespace local;

template <class T> auto buffer(size_t n) {
    auto p = static_cast<T *>(std::aligned_alloc(64, (n * sizeof(T) + 63) / 64 * 64));
    if (!p) {
        throw std::bad_alloc();
    }
    return std::unique_ptr<T[], decltype(&std::free)>(p, &std::free);
}

struct Data {
    size_t n{};
    std::vector<Group> groups;
    decltype(buffer<uint32_t>(1)) words, payload;
    decltype(buffer<double>(1)) xyz;

    explicit Data(size_t capacity)
        : words(buffer<uint32_t>(capacity * 3)), payload(buffer<uint32_t>(capacity * 2)),
          xyz(buffer<double>(capacity * 3)) {}

    // Packets for general readers begin at multiples of 16. The payload
    // packets restart at group boundaries so the final group needs no pad.
    template <class Fn> void append(uint32_t id, size_t count, Fn sample) {
        const auto end = n + count;
        groups.push_back({id, uint32_t(end)});
        for (size_t i = n; i < end; i += lanes) {
            const size_t stride = std::min(lanes, end - i);
            auto *p = payload.get() + 2 * i;
            for (size_t j = 0; j < stride; ++j) {
                const auto a = sample(i + j - n);
                p[j] = a.lo;
                p[j + stride] = a.hi;
            }
        }
        n = end;
    }

    template <class Fn> void visit(Fn sample) const {
        size_t first = 0;
        for (const auto &g : groups) {
            for (size_t i = first; i < g.end; i += lanes) {
                const size_t stride = std::min(lanes, g.end - i);
                const auto *p = payload.get() + 2 * i;
                for (size_t j = 0; j < stride; ++j) {
                    sample(i, j, stride, Address{g.block, p[j], p[j + stride]});
                }
            }
            first = g.end;
        }
    }

    void pack() {
        visit([&](size_t i, size_t j, size_t, Address a) {
            const size_t k = i + j, first = k / lanes * lanes;
            const size_t stride = std::min(lanes, n - first);
            auto *b = words.get() + 3 * first + k % lanes;
            b[0] = a.block;
            b[stride] = a.lo;
            b[2 * stride] = a.hi;
            const auto v = local::restore(a);
            auto *q = xyz.get() + 3 * first + k % lanes;
            q[0] = v.x;
            q[stride] = v.y;
            q[2 * stride] = v.z;
        });
    }
};

inline Camera camera(Point p) {
    return {p, fly::orientation(fly::rad(113), fly::rad(-3), fly::rad(17)), fly::rad(56)};
}

enum class Distribution { mixed, nearby, distant };
constexpr uint32_t blockCount = uint32_t(grid::nx * grid::ny * grid::nz);
constexpr Point high{100000.123456789, -200000.11111111, 12000.056789};
constexpr Point lowEye{-4400.123456789, 9230.11111111, 59.056789};

inline void randomData(Data &d, size_t n, size_t group, Point eye, Distribution distribution) {
    d.groups.clear();
    d.n = 0;
    std::mt19937_64 rnd(0x951ea);
    const auto middle = grid::store({eye.x, eye.y, eye.z}).block;
    const auto offset = [&]() { return int64_t(rnd() % 3) - 1; };
    while (d.n < n) {
        const auto id =
            distribution == Distribution::nearby
                ? uint32_t(middle + offset() + grid::nx * (offset() + grid::ny * offset()))
                : uint32_t(rnd() % blockCount);
        const auto size = distribution == Distribution::mixed ? size_t(1) : group;
        d.append(id, std::min(n - d.n, size),
                 [&](size_t) { return Address{id, uint32_t(rnd()), uint32_t(rnd())}; });
    }
    d.pack();
}
} // namespace fixture
