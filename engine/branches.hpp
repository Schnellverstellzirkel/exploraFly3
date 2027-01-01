#pragma once
#include <cstdint>
#include <vector>

namespace fly::branches {
enum Species { spruce, pine, birch, speciesCount };

inline constexpr int variants = 4;
inline constexpr int levels = 3;
// The close root surface shares the third ring of the main stem.
inline constexpr int stemSides = 12;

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

    // Curve of the Hill Country main stem in the same local coordinates
    // as the mesh. The horizontal path is t * tip + t * (1 - t) * bend.
    struct Stem {
        double x, y, bendX, bendY, foot, fork, calibre;
        struct Limb {
            double x, y, z, bendX, bendY, bendZ;
        };
        Limb limbs[4];
    };
    Stem stems[speciesCount][variants]{};

    // Each terminal strip is also a socket for the corresponding 3D shoot.
    // vertex is absolute in vertices, count includes both sides of each row.
    struct Socket {
        uint32_t vertex;
        uint16_t count, tile;
    };

    struct Span {
        uint32_t start{}, count{};
    };

    std::vector<Socket> sockets;
    Span clusters[speciesCount][variants]{};

    // RGBA8_UNORM, tightly packed mips. Bind a trilinear clamp sampler.
    static constexpr int width = 1024, mips = 6;
    std::vector<uint8_t> atlas;
};

// One startup build, then reuse the immutable meshes. The vertex shader
// pulls uvec4 data with gl_VertexIndex. Draw double-sided with depth writes.
// The same three atlas slots can hold a regional set of growth forms.
// Hill Country uses low juniper, tall riparian hardwood and spreading oak.
enum class Habitat { boreal, hillCountry };
Library build(Habitat habitat = Habitat::boreal);
} // namespace fly::branches
