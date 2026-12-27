#pragma once
#include "crowns-cache.hpp"
#include "contact.lakes.hpp"
#include "survey.hpp"
#include "pass.hpp"
#include "visibility.hpp"
#include <vector>

namespace fly {
// Rolling window into the two Norwegian surveys. The lenses can turn through
// 360 degrees in one frame, so all directions get the same guaranteed radius.
class ForestPages {
    using Request = crown_stream::Request;
    static constexpr int side = int(regionWidth / pageMetres);
    static_assert(side == 320);
    static constexpr int guard = 4;

    struct Offset {
        int x, y, d2;
    };

    struct Centre {
        int x, y;
        bool operator==(const Centre &) const = default;
    };

  public:
    static constexpr int range = 4000;
    static constexpr int padding = 10;
    static constexpr auto capacity = crown_stream::capacity;
    static constexpr auto bytes = capacity * sizeof(PackedCrown);

    struct Update {
        unsigned loaded{}, records{}, waited{}, liveChunks{};
    };

    const int width, height;
    const Point origin;
    std::vector<PageBounds> bounds;
    std::unique_ptr<PackedCrown[]> trees;

    ForestPages(const Terrain &field, Survey &&cover);
    const Survey &landUse() const { return cover; }
    // Quantized vertical correction for the near mesh. 128 * 4 metres
    // span the near diameter plus one complete page on both boundaries.
    int rootOffset(int x, int y, unsigned sample, PackedCrown tree, const ContactLakes &lakes);
    // Free radial soil in centimetres, measured at the streamed stem.
    uint32_t rootingRoom(uint32_t x, uint32_t y, PackedCrown tree) const;

    Update update(unsigned frame, Point eye, PackedCrown *mapped);

    template <class Callback> void visit(unsigned x, unsigned y, Callback callback) const {
        auto key = request(x, y);
        if (unsigned(key.region) < 2) {
            cache.visit(key, callback);
        }
    }

  private:
    // The source is borrowed by the worker. Join before destroying the arrays.
    const Terrain &field;

    struct Soil {
        int page = -1;
        std::array<int16_t, crownCapacity> offset;
    };

    std::array<Soil, 16> soil;
    Survey cover;
    std::vector<uint32_t> roads;
    std::vector<Crown> survey;
    std::vector<Offset> disk;
    std::vector<Request> wants;
    std::array<int, 2> base{};
    Centre centre{};
    bool cold{true};
    unsigned previousSlot{};
    crown_stream::Cache<framesInFlight> cache;
    crown_stream::Prefetch<> loader;

    Request request(int x, int y) const {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return {0, Region::sea};
        }
        return {unsigned(y % side * side + x % side), field.regions.at(x / side, y / side)};
    }

    int index(Request key) const {
        return base[unsigned(key.region)] + int(key.page / side) * width + int(key.page % side);
    }
};
} // namespace fly
