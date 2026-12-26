#pragma once
#include "camera.hpp"
#include "contact.lakes.hpp"
#include "pass.hpp"
#include <vector>

namespace fly::plots {
// The only stored coordinates are survey XY. Reconstruct the supporting
// terrain triangles once per load, including the active island's water guard.
struct Farms {
    enum Shape : unsigned { post, gate, bale, brace };

    enum Batch : unsigned {
        wood,
        stake,
        rail,
        wrap,
        roll,
        strut,
        thinPost,
        thinGate,
        thinBrace,
        bins
    };

    struct Object {
        Point anchor;
        F4 axis, link;
        uint32_t code;

        Shape shape() const { return Shape(code & 3); }
    };

    struct alignas(16) Record {
        F4 origin, axis, link;
    };

    static_assert(sizeof(Record) == 48);

    struct Range {
        uint32_t start{}, count{};
    };

    struct BatchBounds {
        Point centre;
        double radius;
        Range objects;
        Shape type;
    };

    struct Candidate {
        uint32_t index;
        Batch batch;
    };

    std::vector<Object> objects;
    std::vector<BatchBounds> bounds;
    std::vector<Candidate> scratch;
    std::array<Range, bins> visible{};
    std::array<Range, bins> model{};
    Range box{}, ribbon{};
    VkDeviceSize firstIndex{}, stride{};
    Buffer geometry, records;
    Pass solids, strands, shade;

    void place(const Terrain &field, const ContactLakes &lakes,
               const char *path = "assets/olden.farms");
    uint32_t packVisible(const Camera &camera, VkExtent2D extent, Record *out);
    void create(const Gpu &gpu, const Terrain &field, const ContactLakes &lakes, Binding scene,
                const Image &shadow, const Image &cloudShade, const Image &scatter,
                const Image &through, const Image &cloudLayer, const Image &depth,
                const char *path = "assets/olden.farms");
    uint32_t draw(VkCommandBuffer cmd, uint32_t frame, const Camera &camera, Image &hdr,
                  Image &depth);
};
} // namespace fly::plots
