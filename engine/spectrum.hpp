#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace fly::water {
constexpr int N = 128, bands = 4, plane = N * N;
constexpr double gravity = 9.81;
constexpr std::array<double, bands> lengthScale{216., 36., 6., 1.};
constexpr std::array<double, bands> rotation{.0, .481, -.71, 1.116};
constexpr double patchSpan = .85;

// Fractional and integer equilateral lattice coordinates of the eye.
void phase(std::array<F4, bands> &phase, Point eye);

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

    // Two exact integers hold cycles/second in 16.32 fixed point. Preserve
    // the integral part for vertical velocity and the fractional part for
    // phase after long flights without a short animation loop.
    static constexpr double frequency(F4 m) {
        return double(m.z) * 0x1p-16 + double(m.w) * 0x1p-32;
    }
};
} // namespace fly::water
