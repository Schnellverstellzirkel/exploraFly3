#include "sun_field.hpp"
#include <stdexcept>

namespace fly {
void SunField::allocate(const Gpu &gpu, V3 light, V3 centre, double span, uint32_t samples) {
    sun = unit(light);
    if (!(sun.z > .01 && span > 0 && samples >= 4)) {
        throw std::runtime_error("Invalid solar projection");
    }
    plane = {float(centre.x), float(centre.y), float(1. / span), float(span / samples)};
    surface.create(gpu, {samples, samples}, VK_FORMAT_D16_UNORM,
                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
}

void SunField::capture(const Gpu &gpu, const HeightMesh &ground, const Buffer &points,
                       const Buffer &faces, const Buffer &buildings, uint32_t count,
                       const Stand &forest) {
    struct Projection {
        F4 light, plane, lattice, origin;
    };

    Projection data{pack(sun), plane, ground.lattice, forest.params.origin};
    // This scene has one sun and a stationary landscape. The transient
    // passes can be released as soon as the field is ready.
    Raster raster{.depth = surface.format, .cull = VK_CULL_MODE_NONE};
    Pass land, site, trees;
    land.graphics(gpu, "solar_ground.vert", nullptr, raster, {storage(points)}, sizeof(data));
    site.graphics(gpu, "solar_site.vert", nullptr, raster, {storage(buildings)}, sizeof(data));
    trees.graphics(gpu, "solar_tree.vert", "solar_tree.frag", raster,
                   {storage(forest.trees), texture(forest.atlas.surface, gpu.linear),
                    texture(forest.atlas.detail, gpu.linear)},
                   sizeof(data));

    auto cmd = gpu.begin();
    beginDrawing(cmd, nullptr, &surface, true);
    land.bind(cmd, 0, &data);
    vkCmdBindIndexBuffer(cmd, faces.handle, 0, VK_INDEX_TYPE_UINT32);
    vkCmdDrawIndexed(cmd, ground.indices.size(), 1, 0, 0, 0);
    site.bind(cmd, 0, &data);
    vkCmdDraw(cmd, count, 1, 0, 0);
    trees.bind(cmd, 0, &data);
    vkCmdBindIndexBuffer(cmd, forest.geometry.handle, forest.indexOffset, VK_INDEX_TYPE_UINT16);
    const auto &quad = forest.batches.back().command;
    vkCmdDrawIndexed(cmd, quad.indexCount, forest.count, quad.firstIndex, 0, 0);
    vkCmdEndRendering(cmd);
    surface.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly
