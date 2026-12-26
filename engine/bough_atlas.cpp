#include "bough_atlas.hpp"
#include "pass.hpp"

namespace fly {
void BoughAtlas::create(const Gpu &gpu, const branches::Library &library, const Buffer &geometry,
                        const Image &strips) {
    static_assert(branches::speciesCount == 3 && branches::variants == 4);
    constexpr VkExtent2D half{shape.width / 2, shape.height / 2};
    // One (species, variant) layer at a time: 8x8 octahedral views, 2x2 supersampled
    // into 1024x1280 before resolving and building coverage-preserving mips.
    constexpr VkExtent2D size{shape.width * 2, shape.height * 2};
    constexpr auto imageUse =
        VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    surface.create(gpu, shape, VK_FORMAT_R8G8B8A8_UNORM, imageUse, levels, 1, layers);
    detail.create(gpu, half, VK_FORMAT_R8G8B8A8_UNORM, imageUse, levels - 1, 1, layers);
    Image capture, depth;
    capture.create(gpu, size, VK_FORMAT_R32G32_UINT,
                   VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    depth.create(gpu, size, VK_FORMAT_D16_UNORM, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    Mip main[levels], fine[levels - 1];
    Pass project, filter;
    auto data = storage(geometry);
    data.buffer.range = library.vertices.size() * sizeof(branches::Vertex);
    project.graphics(gpu, "bough_atlas.vert", "bough_atlas.frag",
                     {capture.format, depth.format, VK_CULL_MODE_NONE},
                     {data, texture(strips, gpu.linear)});
    filter.compute(gpu, "bough_atlas.comp",
                   {texture(capture, gpu.nearest), main[0].target(surface, 0),
                    main[1].target(surface, 1), main[2].target(surface, 2),
                    main[3].target(surface, 3), fine[0].target(detail, 0),
                    fine[1].target(detail, 1), fine[2].target(detail, 2)},
                   sizeof(uint32_t));
    auto cmd = gpu.begin();
    surface.transition(cmd, storeOnly);
    detail.transition(cmd, storeOnly);
    vkCmdBindIndexBuffer(cmd, geometry.handle, data.buffer.range, VK_INDEX_TYPE_UINT16);
    for (uint32_t s = 0; s < branches::speciesCount; ++s) {
        for (uint32_t variant = 0; variant < branches::variants; ++variant) {
            uint32_t layer = s * branches::variants + variant;
            beginDrawing(cmd, &capture, &depth, true);
            VkClearAttachment clear{VK_IMAGE_ASPECT_COLOR_BIT};
            VkClearRect full{{{}, size}, 0, 1};
            vkCmdClearAttachments(cmd, 1, &clear, 1, &full);
            project.bind(cmd, 0);
            auto d = library.draw[s][variant][0];
            vkCmdDrawIndexed(cmd, d.indexCount, views, d.firstIndex, int(d.firstVertex), 0);
            vkCmdEndRendering(cmd);
            capture.transition(cmd, sampled);
            filter.bind(cmd, 0, &layer);
            vkCmdDispatch(cmd, grid, grid, 1);
        }
    }
    surface.transition(cmd, sampled);
    detail.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly
