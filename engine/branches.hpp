#pragma once
#include <cstdint>
#include <vector>

namespace fly::branches {
enum Species { spruce, pine, birch, speciesCount };

inline constexpr int variants = 4;
inline constexpr int levels = 3;

// Local coordinates are scaled by (crown radius, crown radius, height).
// Use the same species, variant and yaw at every level. LOD 0 is finest.
// The root collar sits at z=0 with a short buried section at the foot.
struct Vertex {
    uint32_t xy, heightLight, normalTint, uv;
};

static_assert(sizeof(Vertex) == 16);

struct Draw {
    uint32_t firstIndex, indexCount, firstVertex;
};

struct Library {
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices; // Local to the draw. Use VK_INDEX_TYPE_UINT16.
    Draw draw[speciesCount][variants][levels]{};

    // RGBA8_UNORM, tightly packed mips. Bind a trilinear clamp sampler.
    static constexpr int width = 1024, mips = 6;
    std::vector<uint8_t> atlas;
};

// One startup build, then reuse the immutable meshes. The vertex shader
// pulls uvec4 data with gl_VertexIndex. Draw double-sided with depth writes.
Library build();
} // namespace fly::branches
