#pragma once
#include "gpu.hpp"
#include <cstdint>
#include <span>
#include <vector>

namespace fly {
struct Terrain;

// One immutable table shared between ground, reflections and placement tests.
void loadLanes(const Gpu &gpu, Buffer &table, const Terrain &field,
               const char *path = "assets/lanes.efl");

namespace lanes {
// Both island roots precede a dense array of 4x4 pages and packed segments.
// List offsets count uint32 pairs from the start of the decoded table.
inline constexpr uint32_t rootSide = 320, pageSide = 4;
inline constexpr uint32_t roots = 2 * rootSide * rootSide;
inline constexpr uint32_t magic = 0x314c4645; // EFL1
inline constexpr uint32_t maxBytes = 32 * 1024 * 1024;
void validate(std::span<const uint32_t> words);
std::vector<uint32_t> read(const char *path);

struct WaterClipStats {
    size_t inputSegments{};
    size_t outputSegments{};
    size_t droppedSubmerged{};
    size_t clippedSegments{};
    size_t streamsKept{};
};

// Clip dry road segments (kinds 0..5) against sea level and flooded lakes in
// the loaded atlas, returning a canonically packed EFL table. Streams stay intact.
std::vector<uint32_t> clipSubmerged(std::span<const uint32_t> words, const Terrain &field,
                                    WaterClipStats *stats = nullptr);

// For offline vegetation placement. Use the validated table from read() and
// the same island-local, SW-origin metres as GLSL laneClearance. The signed
// distance to any dry road footprint is capped at six metres outside it.
double clearance(std::span<const uint32_t> words, int region, double x, double y);
} // namespace lanes
} // namespace fly
