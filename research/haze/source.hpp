#pragma once
#include "renderer.hpp"
#include "scene.hpp"
#include "../skycheck/medium.hpp"

namespace hazelab {
using namespace fly;

struct Source {
    struct Settings {
        uint32_t ground = 256, cells = 64, layers = 9, sectors = 8;
        int samples = 1, steps = 13;
    };

    Settings settings{};
    Pass ground, sectors, build;
    Image surface, skyIntegral, field, flux, ambient;

    void create(const Gpu &gpu, const Renderer &r, Settings cfg, double rho) {
        settings = cfg;
        auto createMap = [&](Image &target, VkExtent2D extent, uint32_t layers = 1) {
            target.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                          VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, layers);
        };
        auto scene = uniform(r.uniforms, sceneStride);
        auto map = [&](const Image &image) { return texture(image, gpu.linear); };
        auto repeat = [&](const Image &image) { return texture(image, gpu.repeat); };
        createMap(surface, {cfg.ground, cfg.ground});
        createMap(skyIntegral, {17, cfg.layers}, cfg.sectors);
        createMap(field, {cfg.cells, cfg.cells}, cfg.layers);
        auto upload = [&](Image &image, const air::Scatter &table) {
            image.upload(gpu, {table.width, table.height}, VK_FORMAT_R32G32B32A32_SFLOAT,
                         table.pixels.data(), sizeof table.pixels);
        };
        // One independent sky for the distant secondary source. Retain the
        // engine's surface irradiance so directional comparisons use the same
        // material boundary, including the direct/diffuse response split.
        air::Scatter source;
        auto medium = skycheck::clear;
        medium.ground = rho;
        skycheck::isotropic(r.sky.sun, source, medium);
        upload(ambient, source);
        upload(flux, r.sky.irradiance.table);
        ground.compute(gpu, "hazesurface.comp",
                       {scene, slot(3, map(r.relief.heights)), slot(4, output(surface)),
                        slot(5, repeat(r.shadow.field)), slot(6, map(r.climate)),
                        slot(7, repeat(r.rock)), slot(14, map(r.vegetation)),
                        slot(17, repeat(r.clouds.shade)), slot(19, map(r.regionalCover)),
                        slot(20, repeat(r.grass)), slot(21, storage(r.laneTable)),
                        slot(22, map(r.basins.coast)), slot(23, map(r.plots)),
                        slot(24, map(r.basins.optics)), slot(25, map(r.lakeMask)),
                        slot(26, map(r.sky.direct)), slot(27, map(flux)),
                        slot(13, repeat(r.strata)), slot(28, storage(r.villages.cover)),
                        slot(30, storage(r.relief.grades)),
                        slot(38, texture(r.relief.ridge.depth.view ? r.relief.ridge.depth
                                                                    : r.shadow.field,
                                         gpu.nearest))},
                       sizeof(cfg.samples));
        sectors.compute(gpu, "hazesectors.comp",
                        {scene, map(r.sky.direct), map(ambient), output(skyIntegral)});
        build.compute(
            gpu, "hazesource.comp",
            {scene, map(r.sky.direct), map(ambient), map(surface), map(skyIntegral), output(field)},
            sizeof(cfg.steps));
    }

    // Rebuild only when the surface, illumination direction or atmospheric
    // profile changes. No dependence on aircraft position, attitude or time.
    void update(VkCommandBuffer cmd, uint32_t slot, Frame *meter = nullptr) {
        auto cfg = settings;
        auto run = [&](Image &image, const Pass &pass, uint32_t x, uint32_t y, uint32_t z,
                       const void *p, const char *label) {
            image.transition(cmd, storeOnly);
            pass.bind(cmd, slot, p);
            vkCmdDispatch(cmd, x, y, z);
            image.transition(cmd, sampled);
            measure(meter, label);
        };
        run(surface, ground, (cfg.ground + 7) / 8, (cfg.ground + 7) / 8, 1, &cfg.samples,
            "surface");
        run(skyIntegral, sectors, cfg.sectors, cfg.layers, 1, nullptr, "sectors");
        run(field, build, (cfg.cells + 7) / 8, (cfg.cells + 7) / 8, cfg.layers, &cfg.steps,
            "source");
    }
};
} // namespace hazelab
