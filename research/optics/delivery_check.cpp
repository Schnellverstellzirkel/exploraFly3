// Neutral exposure sweeps through the game recording pipeline, with
// alternating cuts to catch stale inter prediction. See delivery.md.
#include "camera_pipeline.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

using namespace fly;

int main() try {
    Gpu gpu;
    gpu.open();
    constexpr VkExtent2D size{143, 79}; // Both axes end in partial workgroups.
    constexpr unsigned count = size.width * size.height;
    CameraPipeline camera;
    camera.hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    camera.final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    camera.createOptics(gpu);
    Buffer copy;
    copy.create(gpu, count * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto render = [&](float level, float compression, bool cut, Projection projection) {
        auto &sampling = camera.optics.sampling;
        if (cut) {
            sampling.reset();
        }
        sampling.advance(size, {}, {}, {}, 0.);
        sampling.data.filter.w = 1.f;
        sampling.data.sensor = {compression, 0, 0, -1};
        auto cmd = gpu.begin();
        camera.hdr.transition(cmd, copyTo);
        VkClearColorValue light{{level, level, level, 130.f}};
        vkCmdClearColorImage(cmd, camera.hdr.handle, copyTo.layout, &light, 1, &camera.hdr.range);
        camera.resolve(cmd, 0, true, true, {}, nullptr, projection);
        camera.final.readback(cmd, copy);
        gpu.finish(cmd);
        return static_cast<const uint8_t *>(copy.ptr);
    };

    int reversal = 0, tint = 0, black = 0, white = 255;
    std::vector<int> previous(count);
    for (auto lens : {Projection::wide, Projection::rectified}) {
        for (float strength : {0.f, 1.f}) {
            std::fill(previous.begin(), previous.end(), 0);
            for (int i = 0; i <= 144; ++i) {
                float value = i == 0 ? 0.f : std::exp2(i / 10.f - 13.f);
                auto data = render(value, strength, true, lens);
                for (unsigned j = 0; j < count; ++j, data += 4) {
                    if (data[3] != 255) {
                        throw std::runtime_error("Partial workgroup missed a pixel");
                    }
                    int lo = std::min({data[0], data[1], data[2]});
                    int hi = std::max({data[0], data[1], data[2]});
                    tint = std::max(tint, hi - lo);
                    reversal = std::max(reversal, previous[j] - lo);
                    previous[j] = lo;
                    if (i == 0) {
                        black = std::max(black, hi);
                    } else if (i == 144) {
                        white = std::min(white, lo);
                    }
                }
            }
            // Exercise prediction, then cut from a bright frame to black.
            render(2.f, strength, false, lens);
            auto clear = render(0.f, strength, true, lens);
            for (unsigned j = 0; j < count; ++j, clear += 4) {
                black = std::max<int>(black, std::max({clear[0], clear[1], clear[2]}));
            }
        }
    }
    std::printf("Worst reversal %d, neutral spread %d, peak black %d, minimum white %d\n",
                reversal, tint, black, white);
    return reversal <= 1 && tint <= 1 && black <= 1 && white >= 254 ? 0 : 1;
} catch (const std::exception &error) {
    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
