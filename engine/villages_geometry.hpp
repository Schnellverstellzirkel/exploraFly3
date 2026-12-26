#pragma once
#include "space.hpp"
#include <cstdint>
#include <vector>

namespace fly::village {
// Optional static structures share the settlement pass and local lighting.
// Coordinates are in the terrain axes and relative to origin, X/Y in [-64,64] m.
// Every indexed triangle winds outwards, with a constant face normal and material.
// linear is the linear diffuse RGB reflectance at full illumination.
enum class Surface : uint8_t { concrete, asphalt, steel, wood };

struct Vertex {
    V3 position;
    V3 normal;
    V3 linear;
    Surface material = Surface::concrete;
    double occlusion = 1.;
};

// A rectangular deck casts a shadow onto the terrain below it. The centre
// is relative to Structure::origin, angle CCW from east. Leave empty to skip.
struct Deck {
    V3 centre;
    double angle{}, halfLength{}, halfWidth{}, thickness{};
};

struct Structure {
    Point origin;
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    Deck deck;
    // Drop a fine structure once even its nearest extent is smaller
    // than this world-space pixel pitch. Zero keeps the structure.
    float maxPixelMetres{};
};
} // namespace fly::village
