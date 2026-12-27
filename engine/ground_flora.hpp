#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace fly::undergrowth {
enum Form { dwarf, fern, tussock, kinds };

constexpr int variants = 12;

// One topology per family, shared by every member. A plant has one contact
// point and flexes continuously from that fixed root. Local units are metres.
struct Vertex {
    uint32_t xy, heightVeins, normal, pigment;
};

static_assert(sizeof(Vertex) == 16);

struct Range {
    uint32_t firstVertex, vertexCount, firstIndex, indexCount;
    float radius;
};

struct Library {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::array<Range, kinds> forms;
};

Library grow();
} // namespace fly::undergrowth
