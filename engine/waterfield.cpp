#include "waterfield.hpp"
#include "wateroptics.hpp"
#include "wavebalance.hpp"

namespace fly::water {
void Basins::create(const Gpu &gpu, const Image &heights, const Image &lakes, Breeze wind) {
    struct Atlas {
        OpticsTable optics;
        WaveBalance gains;
    } table;

    static_assert(OpticsTable::depths == WaveBalance::width);
    static_assert(sizeof table == sizeof(OpticsTable) + sizeof(WaveBalance));
    table.optics.build();
    table.gains.build(wind);
    optics.upload(gpu, {OpticsTable::depths, OpticsTable::rows + WaveBalance::rows},
                  VK_FORMAT_R16G16B16A16_SFLOAT, &table, sizeof table);
    auto dims = heights.extent;
    dims.width = (dims.width + step - 1) / step;
    dims.height = (dims.height + step - 1) / step;
    coast.create(gpu, dims, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    Pass pre;
    pre.compute(gpu, "waterfield.comp",
                {texture(heights, gpu.linear), texture(lakes, gpu.linear), output(coast)},
                sizeof(F4));
    V3 dir = unit({wind.direction.x, wind.direction.y, 0}, east);
    F4 breeze{float(dir.x), float(dir.y), float(wind.speed), float(wind.fetch)};
    auto cmd = gpu.begin();
    coast.transition(cmd, storeOnly);
    pre.bind(cmd, 0, &breeze);
    vkCmdDispatch(cmd, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
    coast.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly::water
