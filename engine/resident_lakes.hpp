#pragma once
#include "resident_runs.hpp"
#include "gpu.hpp"

namespace fly {
struct ContactLakes;
void uploadLakes(const Gpu &gpu, Image &image, std::vector<Lake> &lakes, const Terrain &field,
                 ContactLakes *guard = nullptr);

namespace resident {
struct Blocks {
    std::vector<VkBufferImageCopy> copies;
    std::vector<int> mapping;
    size_t bytes{};
    int stride{}, rows{}, tileWidth{}, tileHeight{};
    void plan(int w, int h, std::span<const Run> runs, int tw, int th);
    void render(uint8_t *dst, int h, std::span<const Run> runs) const;
    void upload(const Gpu &gpu, Image &image, VkExtent2D dims, std::span<const Run> runs,
                VkImageUsageFlags extra = 0) const;
};
} // namespace resident
} // namespace fly
