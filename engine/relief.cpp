#include "relief.hpp"
#include <cstdint>
#include <stdexcept>

namespace fly {
namespace {
constexpr int indexCount = patchCells * patchCells * 6;
constexpr VkDeviceSize stride = RidgeLight::storageCount * sizeof(Patch);

struct Params {
    Lens lens;
    GridFrame grid;
    F4 limits, detail;
};

// The subpixel shoreline reconstruction follows this exact patch lattice.
static_assert(patchCells == 16 && patchSide == 4 && rootLevel == 10 && morphStart == .75);
} // namespace

void Relief::create(const Gpu &gpu, const Terrain &field, const Image *lakeMask,
                    const Survey *cover, const ContactLakes *lakes) {
    tiles.build(field);
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * sizeof(uint16_t));
    auto data = field.grades.payload();
    const auto limit = gpu.properties.limits.maxStorageBufferRange / sizeof(uint32_t);
    if (data.size() > limit) {
        throw std::runtime_error("Terrain directory exceeds the device's storage range");
    }
    if (lakeMask) {
        outcrop.setup(gpu, field, cover, lakes);
    }
    // Stream both parts to the staging allocation once. The survey directory
    // is large enough that growing an intermediate copy dominates peak memory.
    std::vector<uint32_t> tail;
    if (outcrop.exposure) {
        outcrop.exposure->pack(tail, outcrop.directory, data.size());
        if (tail.size() > limit - data.size()) {
            tail.clear();
            // The collision surface and the renderer must fall back as a pair.
            outcrop.exposure.reset();
            outcrop.directory = {};
        }
    }
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size_bytes(),
                  tail.data(), tail.size() * sizeof(uint32_t));
    instances.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    uint16_t order[indexCount];
    auto ptr = order;
    // Small blocks retain rows in the post-transform cache.
    for (int block = 0; block < patchCells; block += 8) {
        for (int y = 0; y < patchCells; ++y) {
            for (int x = block; x < block + 8; ++x) {
                int a = y * (patchCells + 1) + x, b = a + 1, c = a + patchCells + 1, d = c + 1;
                for (int index : {a, b, d, a, d, c}) {
                    *ptr++ = uint16_t(index);
                }
            }
        }
    }
    indices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, order, sizeof order);
    hasWater = lakeMask != nullptr;
    pipeline.graphics(gpu, "terrain.vert", nullptr, {},
                      {texture(heights, gpu.linear), storage(instances, stride),
                       texture(hasWater ? *lakeMask : heights, gpu.linear), storage(grades)},
                      sizeof(Params));
    if (hasWater) {
        outcrop.create(gpu, texture(heights, gpu.linear), storage(instances, stride),
                       texture(*lakeMask, gpu.linear), storage(grades));
        ridge.create(gpu, outcrop, texture(heights, gpu.linear), storage(instances, stride),
                     texture(*lakeMask, gpu.linear), storage(grades));
    }
}

int Relief::draw(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, Image &depth,
                 const Camera &camera, double density, bool reflection, double level,
                 MeshLimits *selected, VkExtent2D rear, bool clearDepth) {
    auto extent = rear.width ? rear : depth.extent;
    double aspect = double(extent.width) / extent.height;
    double clearance = reflection ? (camera.eye.z - level) * (camera.eye.z - level)
                                  : tiles.clearance2(field, camera.eye);
    // Separate mapped ranges for all three frusta until this slot's fence signals.
    int offset = (rear.width ? 2 : int(reflection)) * maxPatches;
    auto data = static_cast<Patch *>(instances.ptr) + frame * RidgeLight::storageCount + offset;
    MeshLimits limits;
    int count = tiles.select(field, camera, aspect, density, clearance, {data, maxPatches}, true,
                             selected ? selected : &limits, outcrop.dice.pipeline ? 12. : 0.,
                             !reflection && horizon);
    Params params{camera.lens(aspect),
                  relativeGrid(field, camera.eye),
                  {float(clearance), float(level), hasWater ? 1.f : 0.f}};
    int primary = count;
    if (outcrop.dice.pipeline) {
        V3 at = (camera.eye - field.origin) / gridStep;
        // Move only eligible finest patches to the indirect tail. Keep the
        // original index packet intact for the bounded overflow draw.
        for (int i = 0; i < primary;) {
            auto t = data[i];
            if (t.step == .25f && clearance < .71 * .71 * t.range * t.range) {
                double x = std::max(0., std::abs(t.x + 2. - at.x) - 2.) * gridStep;
                double y = std::max(0., std::abs(t.y + 2. - at.y) - 2.) * gridStep;
                if (x * x + y * y <= .71 * .71 * t.range * t.range) {
                    auto w = outcrop.exposure->at(int(t.x), int(t.y));
                    if (w) {
                        --primary;
                        std::swap(data[i], data[primary]);
                        continue;
                    }
                }
            }
            ++i;
        }
        params.detail = pack(outcrop.exposure->gain, outcrop.pitch);
        params.detail.w *= float(2. * std::tan(.5 * camera.verticalFov) / extent.height);
    }
    if (primary < count) {
        params.limits.w = float(offset + primary);
        outcrop.prepare(cmd, frame, &params, count - primary, offset + primary, indexCount);
    }
    beginDrawing(cmd, nullptr, &depth, clearDepth, extent);
    pipeline.bind(cmd, frame, &params);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, indexCount, primary, 0, 0, offset);
    if (primary < count) {
        outcrop.draw(cmd, frame, &params);
    }
    vkCmdEndRendering(cmd);
    return count;
}
} // namespace fly
