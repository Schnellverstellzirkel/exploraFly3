#include "forest_pages.hpp"
#include "lanes.hpp"
#include "villages_clearance.hpp"
#include "erosion.hpp"
#include "patches.hpp"
#include <cstring>
#include <stdexcept>

namespace fly {
namespace {
// Closest possible separation between any eye and any tree in two cells.
constexpr int distance2(int x, int y) {
    int ax = std::max(0, std::abs(x) - 1) * pageMetres;
    int ay = std::max(0, std::abs(y) - 1) * pageMetres;
    return ax * ax + ay * ay;
}
} // namespace

ForestPages::ForestPages(const Terrain &world, Survey &&data)
    : width(world.width / gridSide * side), height(world.height / gridSide * side),
      origin(world.origin), bounds(width * height),
      trees(std::make_unique_for_overwrite<PackedCrown[]>(capacity)), field(world),
      cover(std::move(data)), roads(lanes::read("assets/lanes.efl")),
      survey(cover.observed.empty() && !cover.cells[unsigned(Region::olden)].empty()
                 ? readCrowns()
                 : std::move(cover.observed)),
      loader({field, cover, roads, survey}) {
    for (int y = 0; y < height; y += side) {
        for (int x = 0; x < width; x += side) {
            auto id = unsigned(field.regions.at(x / side, y / side));
            if (id < base.size()) {
                base[id] = y * width + x;
            }
        }
    }
    constexpr int radius = range + padding + guard * pageMetres;
    constexpr int reach = radius / pageMetres + 1;
    for (int j = -reach; j <= reach; ++j) {
        for (int i = -reach; i <= reach; ++i) {
            int d2 = distance2(i, j);
            if (d2 <= radius * radius) {
                disk.push_back({i, j, d2});
            }
        }
    }
    std::sort(disk.begin(), disk.end(), [](Offset a, Offset b) { return a.d2 < b.d2; });
    wants.reserve(disk.size());
}

int ForestPages::rootOffset(int x, int y, unsigned sample, PackedCrown tree,
                            const ContactLakes &lakes) {
    auto &tile = soil[(y & 7) * 8 + (x & 7)];
    if (tile.page != y * width + x) {
        tile.offset.fill(INT16_MIN);
        tile.page = y * width + x;
    }
    auto &z = tile.offset[sample];
    if (z == INT16_MIN) {
        double u = (x * pageMetres + (tree.xy() & 65535u) / 512.) / gridStep;
        double v = (y * pageMetres + (tree.xy() >> 16) / 512.) / gridStep;
        int i = int(u), j = int(v);
        auto cell = erosion::detail::read(field, i, j, 0., {});
        cell.protectedMask |= lakes.guard(i, j);
        double h = cell.ground(u - i, v - j, double(patchSide) / patchCells).height;
        z = int16_t(
            std::clamp(std::lround((h - altitude(uint16_t(tree.size))) * 256.), -32767l, 32767l));
    }
    return z;
}

uint32_t ForestPages::rootingRoom(uint32_t x, uint32_t y, PackedCrown tree) const {
    int region = int(request(x, y).region);
    double u = (x % side) * pageMetres + (tree.xy() & 65535u) / 512.;
    double v = (y % side) * pageMetres + (tree.xy() >> 16) / 512.;
    double gap = std::min(roads.empty() ? 6. : lanes::clearance(roads, region, u, v),
                          village::clearance(cover.clearance, region, u, v));
    return uint32_t(std::clamp(std::floor(100. * (gap - .15)), 0., 511.));
}

ForestPages::Update ForestPages::update(unsigned frame, Point eye, PackedCrown *mapped) {
    cache.reclaim(frame);
    Update result{};
    // Empty space far outside the atlas has no forest. Clamping also bounds
    // distance arithmetic during long flights away from an island.
    auto cell = [](double x, int extent) {
        return int(std::clamp(std::floor(x / pageMetres), -64., double(extent + 64)));
    };
    Centre next{cell(eye.x - origin.x, width), cell(eye.y - origin.y, height)};
    unsigned necessary = 0;
    bool changed = cold || next != centre;
    if (changed) {
        constexpr int outer = range + padding + guard * pageMetres;
        constexpr int inner = range + padding;
        if (!cold) {
            if (loader.outstanding()) {
                loader.cancel();
            }
            // The previous submitted slot is the last one that could read
            // these pages. Reclaim only once its fence has been waited.
            for (auto off : disk) {
                int x = centre.x + off.x, y = centre.y + off.y;
                int dx = x - next.x, dy = y - next.y;
                if (std::abs(dx) <= 40 && std::abs(dy) <= 40 &&
                    distance2(dx, dy) <= outer * outer) {
                    continue;
                }
                auto k = request(x, y);
                if (unsigned(k.region) < 2 && cache.retire(previousSlot, k)) {
                    bounds[index(k)] = {};
                }
            }
            if (previousSlot == frame) {
                cache.reclaim(frame);
            }
        }
        centre = next;
        cold = false;
        wants.clear();
        for (auto off : disk) {
            auto k = request(next.x + off.x, next.y + off.y);
            if (unsigned(k.region) >= 2 || cache.contains(k)) {
                continue;
            }
            wants.push_back(k);
            necessary += unsigned(off.d2 <= inner * inner);
        }
    }
    previousSlot = frame;
    // At startup and cuts the view must be complete before recording. During
    // ordinary flight only the speculative annulus needs new pages. Consume
    // it in bounded batches, even when the camera is stationary.
    size_t cursor = 0;
    const size_t count = changed ? wants.size() : 0;
    while (cursor < count || loader.outstanding()) {
        if (cursor < count) {
            cursor += loader.enqueue(std::span<const Request>(wants).subspan(cursor));
            if (!loader.outstanding()) {
                // Earlier epochs can still occupy the producer's request queue.
                std::this_thread::yield();
                continue;
            }
        }
        auto *page = loader.front();
        if (!page && result.loaded < necessary) {
            ++result.waited;
            page = loader.front(true);
        }
        if (!page) {
            if (cursor < count) {
                continue;
            }
            break;
        }
        const auto key = page->key;
        auto rangeInfo = page->range;
        if (!cache.insert(key, rangeInfo.count)) {
            throw std::runtime_error("Forest window exceeds verified two-disc capacity");
        }
        bounds[index(key)] = {rangeInfo.minZ, rangeInfo.maxZ};
        cache.visit(key, [&](crown_stream::Run run) {
            auto length = run.count * sizeof(PackedCrown);
            auto first = page->packed.data() + run.source;
            std::memcpy(&trees[run.first], first, length);
            std::memcpy(mapped + run.first, first, length);
        });
        result.records += rangeInfo.count;
        ++result.loaded;
        loader.release();
        if (cursor == count && result.loaded >= necessary + 128) {
            break;
        }
    }
    result.liveChunks = cache.liveChunks();
    return result;
}
} // namespace fly
