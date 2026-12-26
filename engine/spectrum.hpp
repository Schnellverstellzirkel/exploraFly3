#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace fly::water {
constexpr int N = 128, bands = 4, plane = N * N;
constexpr double gravity = 9.81, loop = 240.;
constexpr std::array<double, bands> lengthScale{216., 36., 6., 1.};
constexpr std::array<double, bands> rotation{.0, .481, -.71, 1.116};

struct Breeze {
    double speed = 4.8, fetch = 18000.;
    V3 direction = unit({.91, .37, 0});
};

struct Moments {
    double variance{}, slope2{}, east2{}, north2{};
};

struct Spectrum {
    Breeze breeze;
    std::vector<F4> modes;
    std::array<Moments, bands> energy{};
    void build(Breeze wind, uint32_t seed = 324782u);
    double density(double k) const;
    double peak() const;

    static constexpr int signedIndex(int x) { return x < N / 2 ? x : x - N; }
};
} // namespace fly::water
