#include "lettering.hpp"
#include "pass.hpp"
#include "space.hpp"
#include <cstdio>
#include <exception>

using namespace fly;

struct Error {
    double legacy{}, current{}, bias{};
    int count{};

    void add(F4 s) {
        double now = s.x - s.z, before = s.y - s.z;
        legacy += before * before;
        current += now * now;
        bias += now;
        count++;
    }

    void show(const char *label) const {
        printf("%s · %d probes · RMS %.5f → %.5f · mean bias %+.5f\n", label, count,
               std::sqrt(legacy / count), std::sqrt(current / count), bias / count);
    }
};

int main() try {
    constexpr int width = 64, height = 32, groups = 3 * 3 * 6, total = width * height * groups;
    Gpu gpu;
    gpu.open();
    wyvern::Lettering type;
    Image sheet;
    sheet.upload(gpu, {type.width, type.width}, VK_FORMAT_R8G8B8A8_UNORM, type.atlas.data(),
                 type.atlas.size() * sizeof(wyvern::Lettering::Ink), type.levels);
    Buffer samples;
    samples.create(gpu, total * sizeof(F4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    Pass probe;
    probe.compute(gpu, "naval-probe.comp", {storage(samples), slot(6, texture(sheet, gpu.linear))});
    auto cmd = gpu.begin();
    probe.bind(cmd, 0);
    vkCmdDispatch(cmd, width / 8, height / 8, groups);
    VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    memory.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    memory.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    memory.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    VkDependencyInfo info{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    info.memoryBarrierCount = 1;
    info.pMemoryBarriers = &memory;
    vkCmdPipelineBarrier2(cmd, &info);
    gpu.finish(cmd);
    Error all, scale[6], stretch[3];
    for (int i = 0; i < total; ++i) {
        auto value = static_cast<const F4 *>(samples.ptr)[i];
        if (!(value.x >= 0 && value.x <= 1 && value.y >= 0 && value.y <= 1 && value.z >= 0 &&
              value.z <= 1 && value.w == 1)) {
            return 1;
        }
        all.add(value);
        int group = i / (width * height);
        scale[group % 6].add(value);
        stretch[group / 6 % 3].add(value);
    }
    all.show("All sizes");
    constexpr const char *names[]{"3px", "5px", "8px", "12px", "22px", "44px"};
    for (int i = 0; i < 6; ++i) {
        scale[i].show(names[i]);
    }
    stretch[0].show("1:1");
    stretch[1].show("1.8:1");
    stretch[2].show("3.8:1");
    return all.current < all.legacy && std::abs(all.bias / all.count) < .01 ? 0 : 2;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
