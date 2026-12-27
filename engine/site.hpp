#pragma once
#include <cstdint>
#include <span>
#include <vector>

namespace fly {
struct HeightMesh;
struct RoadSpan;

// Position stays full precision. Only quantities local to one piece of
// cladding use half precision. See airfield_props.vert for the GPU layout.
struct SiteVertex {
    float x, y, z;
    uint32_t surface;
    _Float16 u, v, tone, span;
};

static_assert(sizeof(SiteVertex) == 24);

struct SiteGeometry {
    std::vector<SiteVertex> vertices;
    uint32_t firstThin;
};

SiteGeometry buildSite(const HeightMesh &ground, std::span<const uint8_t> data,
                       std::span<const RoadSpan> decks);
} // namespace fly
