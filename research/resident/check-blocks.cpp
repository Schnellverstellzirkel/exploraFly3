#include "legacy.hpp"
#include "resident_lakes.hpp"
#include "stamp.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
using namespace fly;
using namespace fly::resident;
using resident_lab::Mark;

namespace {
void checkImage(const Gpu &gpu, Image &image, const std::vector<uint8_t> &expected) {
    Buffer output;
    output.create(gpu, expected.size(), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    image.transition(cmd, copyFrom);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {image.extent.width, image.extent.height, 1};
    vkCmdCopyImageToBuffer(cmd, image.handle, copyFrom.layout, output.handle, 1, &copy);
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    gpu.finish(cmd);
    if (std::memcmp(expected.data(), output.ptr, expected.size())) {
        throw std::runtime_error("R8 GPU mask differs");
    }
}

void trial(const Gpu &gpu, const Terrain &field, int tw, int th, int repeats, bool compare) {
    const auto dims = VkExtent2D{uint32_t(field.width), uint32_t(field.height)};
    for (int r = 0; r < repeats; r++) {
        Mark clock;
        if (!tw) {
            Image image;
            Lakes baseline;
            resident_lab::reference(baseline, field);
            clock.elapsed("old");
            image.upload(gpu, dims, VK_FORMAT_R8_UNORM, baseline.water.data(),
                         baseline.water.size());
            clock.elapsed("transfer");
            continue;
        }
        Runs runs;
        std::vector<Lake> bodies;
        runs.find(field, bodies);
        clock.elapsed("runs");
        Blocks blocks;
        blocks.plan(field.width, field.height, runs.spans, tw, th);
        clock.elapsed("plan");
        Image image;
        blocks.upload(gpu, image, dims, runs.spans, compare ? VK_IMAGE_USAGE_TRANSFER_SRC_BIT : 0);
        clock.elapsed("transfer");
        std::fprintf(stderr, "%dx%d blocks %dx%d · %zu regions · %zu bytes · %.3f%%\n", field.width,
                     field.height, tw, th, blocks.copies.size(), blocks.bytes,
                     100. * blocks.bytes / field.values.size());
        if (compare) {
            Lakes ref;
            resident_lab::reference(ref, field);
            checkImage(gpu, image, ref.water);
        }
    }
}

void verify(const Gpu &gpu) {
    Terrain t;
    t.width = 355;
    t.height = 267;
    t.values.resize(t.width * t.height);
    for (int choice = 0; choice < 4; choice++) {
        for (int y = 0; y < t.height; y++) {
            for (int x = 0; x < t.width; x++) {
                bool wet = choice == 0   ? false
                           : choice == 1 ? true
                           : choice == 2 ? x >= t.width - 128 || y < 12
                                         : x < 99 || y < 23 || x > 315 || y > 190 ||
                                               ((x % 3 == 0 || y % 5 == 1) && y < 167);
                t.values[y * t.width + x] = wet ? 24500 : 1400;
            }
        }
        trial(gpu, t, 64, 32, 1, true);
    }
}
} // namespace

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    if (argc == 1) {
        verify(gpu);
        return 0;
    }
    if (argc < 6) {
        std::fprintf(stderr, "usage: resident-blocks [WIDTH HEIGHT REPEATS COLUMNS FILE...]\n");
        return 2;
    }
    Terrain t;
    t.load({argv + 5, size_t(argc - 5)}, std::atoi(argv[4]));
    int tw = std::atoi(argv[1]), th = std::atoi(argv[2]), repeats = std::atoi(argv[3]);
    if (tw < 0 || th < 1 || tw % 4) {
        return 2;
    }
    trial(gpu, t, tw, th, std::max(repeats, 1), repeats == 0);
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
