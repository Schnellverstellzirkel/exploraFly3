#pragma once
#include "terrain.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace fly::itinerary {
// Approximate local landmarks every 15 s along a neutral flight in the
// default wind. They are hints for exploration and never drive the stick.
struct Waypoint {
    int16_t x, y, z;

    constexpr V3 offset() const { return {double(x), double(y), double(z)}; }
};

// Air-relative launch angles in radians. All coordinates in metres
// east and north of the island centre, z above the game water plane.
struct Route {
    Region region;
    std::string_view name;
    V3 offset;
    double bearing, slope, bank;
    double azimuth, elevation;
    double base, cover;
    std::array<Waypoint, 4> waypoints;

    V3 sun() const { return orientation(azimuth, elevation).forward; }

    std::optional<Point> position(const Terrain &field) const {
        // Independent surveys share the fjord climate ID and have their
        // own terrain. Their launch clearances have not been tested.
        if (!field.surveyPath.empty()) {
            return std::nullopt;
        }
        for (int j = 0; j < field.height / gridSide; ++j) {
            for (int i = 0; i < field.width / gridSide; ++i) {
                if (field.regions.at(i, j) == region) {
                    Point centre{field.origin.x + (i + .5) * regionWidth,
                                 field.origin.y + (j + .5) * regionWidth, 0};
                    return centre + offset;
                }
            }
        }
        return std::nullopt;
    }
};

// Feed bearing, slope and bank directly to launch() at 125 m/s.
// The controls and speed trim remain entirely with the player.
// clang-format off
inline constexpr std::array routes{
    Route{Region::olden, "Oldedalen", {5009.4529, 5600.4988, 985.7964},
          rad(184.782), rad(-2), rad(-1.5), rad(193.1), rad(51.4), 2280, 0,
          {{{4947, 3780, 912}, {4944, 1959, 849}, {4999, 129, 799}, {5113, -1709, 742}}}},
    Route{Region::fjord, "Geiranger bend", {-3330, 9190, 90},
          rad(159.2), 0, rad(-21.1), rad(108.2), rad(33), 2150, .18,
          {{{-2240, 7667, 90}, {-595, 6770, 90}, {1317, 6673, 89}, {3115, 7404, 90}}}},
    Route{Region::skye, "Storr coast", {11450, -9300, 520},
          rad(336), 0, rad(19), rad(95.4), rad(19.3), 1440, .18,
          {{{11140, -7443, 518}, {11576, -5587, 508}, {12709, -4011, 499}, {14369, -2974, 497}}}},
    Route{Region::dunes, "Namib dawn", {-9300, -5210, 348},
          rad(16.8), 0, rad(14.25), rad(83), rad(13.3), 2600, .06,
          {{{-8425, -3488, 350}, {-7090, -2078, 351}, {-5401, -1099, 352}, {-3504, -638, 352}}}},
    Route{Region::canyon, "Green River", {-2300, 12900, 220},
          rad(117.2), 0, rad(10.7), rad(87.9), rad(37.3), 2450, .15,
          {{{-674, 11887, 221}, {688, 10555, 217}, {1716, 8973, 220}, {2363, 7226, 219}}}},
    Route{Region::tundra, "Morsardalur", {6100, -8800, 269},
          rad(20.85), 0, rad(4.725), rad(267.4), rad(27.5), 2230, .14,
          {{{6933, -7055, 268}, {7927, -5393, 268}, {9076, -3827, 266}, {10372, -2369, 264}}}},

    // Alternate views in the same region order.
    Route{Region::olden, "Oldevatnet", {5130, -3170, 120},
          rad(335.15), 0, rad(10.8), rad(160.7), rad(48.6), 2350, .18,
          {{{4574, -1378, 120}, {4429, 489, 118}, {4705, 2366, 119}, {5395, 4163, 121}}}},
    Route{Region::fjord, "Vatnedalsvatnet", {-6975.78, -5372.67, 1597.65},
          rad(-2.38783), rad(-.25), rad(34), rad(241), rad(41), 2275, .4,
          {{{-6229, -3626, 1579}, {-4455, -2851, 1566}, {-2664, -3502, 1568}, {-1860, -5143, 1551}}}},
    Route{Region::skye, "Quiraing", {5550, 9000, 442},
          rad(175), 0, rad(12), rad(108.8), rad(27.1), 1800, .25,
          {{{5564, 7168, 434}, {5116, 5416, 430}, {4240, 3852, 425}, {2996, 2578, 421}}}},
    Route{Region::dunes, "Sossusvlei", {1450, -1640, 530},
          rad(182), 0, rad(-13), rad(277), rad(13.3), 2650, .08,
          {{{1730, -3460, 528}, {2505, -5160, 539}, {3720, -6613, 540}, {5294, -7704, 548}}}},
    Route{Region::canyon, "White Rim", {8400, 5800, 465},
          rad(196), 0, rad(31), rad(280.6), rad(25.7), 2650, .07,
          {{{7400, 4348, 471}, {5697, 3958, 473}, {4153, 4833, 477}, {3552, 6567, 484}}}},
    Route{Region::tundra, "Icefall", {200, 2580, 744},
          rad(185), rad(-1.4), rad(15), rad(92.6), rad(27.5), 1970, .27,
          {{{-180, 800, 700}, {-1098, -749, 654}, {-2458, -1910, 609}, {-4121, -2566, 565}}}},
};
// clang-format on
} // namespace fly::itinerary
