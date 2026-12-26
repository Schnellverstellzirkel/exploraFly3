#pragma once
#include "flight.hpp"
#include "itinerary.hpp"
#include "timeline.hpp"
#include "wind.hpp"
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace fly::itinerary {
inline constexpr std::array layout{Region::skye,   Region::olden, Region::canyon,
                                   Region::tundra, Region::fjord, Region::dunes};

// Place a single decoded tile at its normal six-region atlas location.
// Leave the normal atlas lookup to Route::position().
inline Point atlasCentre(Region id) {
    for (int i = 0; i < int(layout.size()); ++i) {
        if (layout[i] == id) {
            return {(i % 3 - 1) * regionWidth, (i / 3 - 1) * regionWidth, 0};
        }
    }
    throw std::invalid_argument("Unknown survey region");
}

inline void loadGameAtlas(Terrain &world) {
    std::array<std::string, layout.size()> paths;
    std::array<const char *, layout.size()> maps{};
    for (size_t i = 0; i < layout.size(); ++i) {
        paths[i] = "assets/" + std::string(filenames[unsigned(layout[i])]);
        if (std::filesystem::exists(paths[i])) {
            maps[i] = paths[i].c_str();
        }
    }
    world.load(maps, 3, atlasCentre(layout.front()));
}

struct Flight {
    const Terrain &field;
    Wind wind;
    std::int64_t initialTick;
    Airframe a;
    int tick{};

    Flight(const Terrain &map, const Route &route, double epoch = 0., double strength = 1.)
        : field(map), initialTick(std::llround(epoch * Timeline::hz)) {
        wind.sun = route.sun();
        wind.strength = strength;
        auto at = route.position(map);
        if (!at) {
            throw std::runtime_error("Missing survey region");
        }
        auto flow = wind.sample(map, *at, initialTick * Timeline::step);
        a = launch(*at, route.bearing, route.slope, route.bank, 125., flow);
    }

    void step(Pilot input = {}) {
        constexpr double dt = Timeline::step;
        // Keep the addition and scaling order of Journey::step across jumps.
        V3 breeze = wind.sample(field, a.location + a.velocity * (.5 * dt),
                                (double(initialTick + tick) + .5) * dt);
        integrate(a, input, breeze, dt);
        ++tick;
    }
};
} // namespace fly::itinerary
