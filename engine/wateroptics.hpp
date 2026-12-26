#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>

namespace fly::water {

// A material describes inherent optical properties. Loading increases
// continuously within each row group, from clear water to a suspension.
enum class Basin : int { Mineral, Marine, Humic, Clay };

struct Suspension {
    double mass;        // g/m³ suspended particles
    double cdom;        // m⁻¹ dissolved absorption at 440 nm
    double absorption;  // m²/g mineral absorption at 440 nm
    double backscatter; // m²/g mineral backscattering at 550 nm
};

Suspension suspension(Basin basin, double load);

struct OpticsTable {
    static constexpr int depths = 64, loads = 8, families = 4;
    static constexpr int pages = 3;
    static constexpr int rows = loads * families * pages;
    static constexpr double substrate = .12;

    // White, red and blue response pages. Their three alpha channels
    // carry the derivative of white light with respect to bed albedo.
    std::array<_Float16, depths * rows * 4> samples;

    void build();
};

} // namespace fly::water
