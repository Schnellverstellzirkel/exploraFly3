#pragma once
#include "foil.hpp"

namespace fly::wyvern {
struct Hinge {
    double start, end, y, z, sweep, rise;

    double position(double station) const { return y + sweep * (station - start); }

    double height(double station) const { return z + rise * (station - start); }
};

#define HINGE(name, ...) inline constexpr Hinge name{__VA_ARGS__};
#define HINGE_LIMIT(name, value) inline constexpr double name = value;
#include "hinges.inc"
#undef HINGE_LIMIT
#undef HINGE

// The wing, tailplane and fin share the same span/chord construction.
void mainPanel(Builder &b, double side);
void stabilizer(Builder &b, double side);
void verticalFin(Builder &b);
} // namespace fly::wyvern
