#pragma once
#include "camera.hpp"
#include "terrain.hpp"
#include "pass.hpp"
#include "villages_data.hpp"
#include "villages_geometry.hpp"

namespace fly {
struct ContactLakes;
struct Survey;

struct Villages {
    struct Access {
        uint32_t entrances{}, drives{}, foot{}, shared{}, bends{}, parcels{}, bytes{};
        uint32_t planted{};
    } access;

    struct Building {
        Point anchor;
        // Radius in 1/16 m plus one-based index of optional stair profiles.
        uint32_t extent{}, support{};
        uint32_t axis{}, dimension{}, finish{}, bounds{};

        double radius() const { return double(extent & 2047u) / 16.; }

        uint32_t profile() const { return extent >> 11; }
    };

    struct Range {
        uint32_t start{}, count{};
    };

    struct Batch {
        uint32_t offset{}, count{};
    };

    // Two instance bins. Small, distant shapes retain the same measured mass
    // and share one indexed template; close buildings draw the full mouldings.
    static constexpr unsigned levels = 2;
    std::array<Range, levels> ranges{};
    std::array<Batch, levels> batches{};
    std::array<Batch, levels> shadowBatches{};

    struct Extension {
        Point anchor;
        float radius;
        int32_t firstVertex;
        Range indices;
        bool visible{};
        bool shadowVisible{};
        uint32_t axis{}, dimension{}, offset{};
        float centreZ{};
        float maxPixelMetres{};
    };

    struct Prop {
        Point anchor;
        uint32_t axis{};
        uint16_t mesh{};
        float slope{}, maxDist2{};
    };

    struct PropCluster {
        Point centre;
        float radius{};
        float maxDist2{};
        uint32_t first{}, count{};
    };

    struct RoofCluster {
        Point centre;
        float radius{};
        uint32_t first{}, count{};
    };

    static constexpr unsigned propMeshes = 13;
    std::array<Range, propMeshes> propRanges{};
    std::array<int32_t, propMeshes> propVertexOffsets{};
    std::array<Batch, propMeshes> propBatches{};

    std::vector<Extension> extensions;
    std::vector<Building> roofs;
    std::vector<RoofCluster> roofClusters;
    std::vector<uint32_t> farNoShadow;
    std::vector<Prop> props;
    std::vector<PropCluster> propClusters;
    std::vector<village::TreadCurve> stairs;
    VkDeviceSize indexOffset{}, stride{};
    Buffer geometry, instances, cover;
    Pass surface, shade;
    VkSampler point{};
    std::array<VkImageView, framesInFlight> receivers{};
    bool shadows = true;
    bool useCloudLayer{};

    // Layout feeds the forest before we bind its light map to structures.
    void layout(const Terrain &field, const ContactLakes &lakes, Survey &land);
    void settle(const Gpu &gpu, const Terrain &field, const ContactLakes &lakes, Survey &land);
    void create(const Gpu &gpu, Binding scene, const Image &shadow, const Image &cloudShade,
                const Image &scatter, const Image &through, const Image &grove,
                const Image &aircraft, std::span<const village::Structure> structures = {},
                const Image *cloudLayer = nullptr);
    uint32_t draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                  Image &depth, double density = 180., double clearanceSquared = 0.);

    // Load-time placement and allocation-free per-frame culling.
    void place(const Terrain &field, const ContactLakes *lakes = nullptr);
    uint32_t packVisible(const Camera &camera, VkExtent2D size, void *destination,
                         double density = 180., double clearanceSquared = 0.);
};
} // namespace fly
