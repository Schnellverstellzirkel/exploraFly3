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
                       const Buffer &faces, const Buffer &buildings,
                       const SiteGeometry &geometry, const Stand &forest,
                       std::span<const Stand::Tree> canopy) {
    struct Projection {
        F4 light, plane, lattice, origin;
        SolarPages::Layout layout;
    };

    SolarPages split;
    split.build(sun, ground, geometry.vertices, forest.params.origin, canopy);
    layout = split.layout;
    used = split.allocated;
    triangles = split.triangles.size();
    crowns = split.trees.size();
    Projection data{pack(sun), plane, ground.lattice, forest.params.origin, layout};
    directory.upload(gpu, {split.width, split.height}, VK_FORMAT_R16_UINT, split.map.data(),
                     split.map.size() * 2, 1);
    VkExtent2D size{SolarPages::stride * uint32_t(layout.tile.x),
                    SolarPages::stride * uint32_t(layout.tile.y)};
    // Only one band of supersampled depth lives at a time. Even a full
    // atlas needs at most 34 MiB of temporary depth storage at 4x4.
    uint32_t limit = gpu.properties.limits.maxImageDimension2D;
    uint32_t scale = size.width * 4 <= limit ? 4 : size.width * 2 <= limit ? 2 : 1;
    constexpr uint32_t rows = SolarPages::rowsPerPass, band = SolarPages::stride * rows;
    Image high;
    high.create(gpu, {size.width * scale, band * scale}, surface.format,
                VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    tiles.create(gpu, size, VK_FORMAT_R32_UINT,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    Pass resolve, share;
    share.compute(gpu, "solar_share.comp", {texture(directory, gpu.nearest), output(tiles)},
                  sizeof(F4));
    resolve.compute(gpu, "solar_resolve.comp", {texture(high, gpu.nearest), output(tiles)},
                    sizeof(F4));
    data.light.w = float(scale);
    Buffer refs;
    refs.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, split.triangles.data(),
                triangles * sizeof(SolarPages::Ref), split.trees.data(),
                crowns * sizeof(SolarPages::Ref));
    data.origin.z = float(triangles);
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

    Pass solid, crownsPass;
    solid.graphics(gpu, "solar_patch.vert", "solar_patch.frag", raster,
                   {storage(refs), storage(buildings), storage(points), storage(faces)},
                   sizeof(data));
    crownsPass.graphics(gpu, "solar_crown.vert", "solar_tree.frag", raster,
                        {storage(forest.trees), texture(forest.atlas.surface, gpu.linear),
                         texture(forest.atlas.detail, gpu.linear), storage(refs)},
                        sizeof(data));
    auto cmd = gpu.begin();
    beginDrawing(cmd, nullptr, &surface, true);
    land.bind(cmd, 0, &data);
    vkCmdBindIndexBuffer(cmd, faces.handle, ground.indexOffset(), VK_INDEX_TYPE_UINT16);
    ground.fullResolution([&](uint32_t first, uint32_t n, uint32_t base) {
        vkCmdDrawIndexed(cmd, n, 1, first, base, 0);
    });
    site.bind(cmd, 0, &data);
    // Only the tiled capture has the resolution and coverage storage
    // to distinguish a thin mesh from a solid wall.
    vkCmdDraw(cmd, geometry.firstThin, 1, 0, 0);
    trees.bind(cmd, 0, &data);
    vkCmdBindIndexBuffer(cmd, forest.geometry.handle, forest.indexOffset, VK_INDEX_TYPE_UINT16);
    const auto &quad = forest.batches.back().command;
    vkCmdDrawIndexed(cmd, quad.indexCount, forest.count, quad.firstIndex, 0, 0);
    vkCmdEndRendering(cmd);
    surface.transition(cmd, sampled);

    tiles.transition(cmd, storeOnly);
    data.layout.tile.y = float(rows);
    double slope =
        1. / (SolarPages::pixels * norm2(layout.v.xyz()) * std::max(.01, 1. - sun.z * sun.z));
    auto &ts = split.solidStart;
    auto &cs = split.treeStart;
    for (uint32_t b = 0; b * band < size.height; ++b) {
        data.origin.w = float(b * rows);
        beginDrawing(cmd, nullptr, &high, true);
        solid.bind(cmd, 0, &data);
        vkCmdDraw(cmd, 3 * (ts[b + 1] - ts[b]), 1, 3 * ts[b], 0);
        crownsPass.bind(cmd, 0, &data);
        vkCmdDrawIndexed(cmd, quad.indexCount, cs[b + 1] - cs[b], quad.firstIndex, 0, cs[b]);
        vkCmdEndRendering(cmd);
        high.transition(cmd, sampled);
        F4 args{float(b * band), float(scale), float(slope * layout.u.z),
                float(slope * layout.v.z)};
        resolve.bind(cmd, 0, &args);
        uint32_t h = std::min(band, size.height - b * band);
        vkCmdDispatch(cmd, (size.width + 7) / 8, (h + 7) / 8, 1);
        if (b % 4 == 3 && (b + 1) * band < size.height) {
            // Bound one queue submission even on an integrated device.
            gpu.finish(cmd);
            cmd = gpu.begin();
            vkCmdBindIndexBuffer(cmd, forest.geometry.handle, forest.indexOffset,
                                 VK_INDEX_TYPE_UINT16);
        }
    }
    // Replicate canonical texels into neighbours' filter aprons. Physical
    // placement can slightly change rasterization at subpixel edges.
    tiles.transition(cmd,
                     {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                      VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT});
    share.bind(cmd, 0, &layout.tile);
    vkCmdDispatch(cmd, split.width, split.height, 1);
    tiles.transition(cmd, sampled);
    gpu.finish(cmd);
}
} // namespace fly
