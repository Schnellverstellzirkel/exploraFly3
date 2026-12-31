#pragma once
#include "gpu.hpp"
#include "terrain.hpp"

namespace fly {
constexpr uint32_t regionalSide = gridSide / 2;
constexpr uint32_t regionalArea = regionalSide * regionalSide;
constexpr uint32_t regionalBytes = regionalArea * 2;
constexpr uint32_t regionalCount = unsigned(Region::tundra) - unsigned(Region::skye) + 1;

// One 20 m RG8 sample per four terrain points, row order south to north.
// SKYE stores fractional vegetation inferred from NIR and red plus visible albedo.
void readRegionalCover(Region region, std::span<uint8_t> out);
void loadRegionalCover(const Gpu &gpu, Image &image, const Terrain &field);
// Pass the freshly loaded survey to exclude generated trees from wet channels.
struct Survey;
void loadGrass(const Gpu &gpu, Image &target, const Terrain *field=nullptr, Survey *cover=nullptr);
} // namespace fly
