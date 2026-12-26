#include "renderer.hpp"
#include "scene.hpp"
#include "resident_lakes.hpp"
#include "material.hpp"
#include "survey.hpp"
#include "plots.hpp"
#include "lanes.hpp"
#include "lanes_bridge.hpp"
#include "regional.hpp"
#include <cstring>

namespace fly {
namespace {
struct RearFrame {
    Lens lens;
    F4 origin, image;
};

static_assert(sizeof(RearFrame) == 96);

void run(VkCommandBuffer cmd, VkExtent2D dims) {
    vkCmdDispatch(cmd, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
}
} // namespace

void Renderer::create(const Gpu &gpu, const Terrain &field, VkExtent2D size) {
    sky.create(gpu);
    waterSky.create(gpu, sky);
    {
        water::Spectrum source;
        source.build({});
        waves.create(gpu, source);
        filters.create(gpu, waves.surface);
        for (int i = 0; i < water::bands; i++) {
            double theta = water::rotation[i];
            waveInfo[i] = pack({std::cos(theta), std::sin(theta), 1. / water::lengthScale[i]},
                               source.energy[i].slope2);
        }
    }
    loadMaterial(gpu, rock, "assets/rock.mat.zst");
    loadMaterial(gpu, strata, "assets/strata.mat.zst");
    loadMaterial(gpu, talus, "assets/talus.mat.zst");
    Survey cover;
    cover.read(field);
    cover.upload(gpu, vegetation);
    loadRegionalCover(gpu, regionalCover, field);
    loadGrass(gpu, grass, &field);
    loadPlots(gpu, plots, field);
    loadLanes(gpu, laneTable, field);
    uploadLakes(gpu, lakeMask, lakes, field, &contactLakes);
    relief.create(gpu, field, &lakeMask);
    basins.create(gpu, relief.heights, lakeMask);
    shadow.create(gpu, relief.heights);
    {
        auto dims = relief.heights.extent;
        climate.create(gpu, dims, VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        Pass pre;
        pre.compute(gpu, "relief.comp", {texture(relief.heights, gpu.linear), output(climate)});
        auto cmd = gpu.begin();
        climate.transition(cmd, storeOnly);
        pre.bind(cmd, 0);
        run(cmd, dims);
        climate.transition(cmd, sampled);
        gpu.finish(cmd);
    }
    depth.create(gpu, size, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                   VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
    final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                 VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    uniforms.create(gpu, sceneStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto scene = uniform(uniforms, sceneStride);
    clouds.create(gpu);
    loadMaterial(gpu, paint, "assets/enamel.mat.zst");
    panorama.create(gpu, {256, 128}, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    4);
    aircraft.create(gpu, scene, sky.view, shadow.field, clouds.shade, paint, panorama);
    VkExtent2D fogSize{96, 54};
    for (auto img : {&scatter, &through}) {
        img->create(gpu, fogSize, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 48);
    }
    mist.compute(gpu, "mist.comp",
                 {scene, texture(sky.direct, gpu.linear), texture(sky.indirect, gpu.linear),
                  texture(shadow.field, gpu.repeat), output(scatter), output(through),
                  slot(6, texture(clouds.shade, gpu.repeat))});
    VkExtent2D reflected{(size.width + 15) / 16 * 8, (size.height + 15) / 16 * 8};
    mirrorZ.create(gpu, reflected, VK_FORMAT_D32_SFLOAT,
                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    mirror.create(gpu, reflected, VK_FORMAT_R16G16B16A16_SFLOAT,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 4);
    clouds.createViews(gpu, scene, size, reflected);
    villages.create(gpu, field, scene, shadow.field, clouds.shade, scatter, through,
                    lanes::structures(field), &clouds.view, &contactLakes);
    forest.create(gpu, field, scene, shadow.field, clouds.shade, scatter, through, clouds.view,
                  std::move(cover));
    auto illumination = [&](Pass &pass, const char *shader, Binding surface, Image &target,
                            Mip *levels) {
        bool planar = &target == &mirror;
        bool rear = levels == nullptr;
        pass.compute(gpu, shader,
                     {scene,
                      surface,
                      texture(planar ? waterSky.view : sky.view, gpu.linear),
                      texture(relief.heights, gpu.linear),
                      rear ? output(target) : levels[0].target(target, 0),
                      texture(shadow.field, gpu.repeat),
                      texture(climate, gpu.linear),
                      texture(rock, gpu.repeat),
                      rear ? texture(lakeMask, gpu.linear) : levels[1].target(target, 1),
                      rear ? texture(panorama, gpu.linear) : levels[2].target(target, 2),
                      rear ? texture(filters.map, gpu.repeat) : levels[3].target(target, 3),
                      slot(13, texture(strata, gpu.repeat)),
                      slot(14, texture(vegetation, gpu.linear)),
                      slot(15, texture(clouds.body, gpu.repeat)),
                      slot(16, texture(clouds.source, gpu.linear)),
                      slot(17, texture(clouds.shade, gpu.repeat)),
                      slot(18, texture(planar ? clouds.mirror : sky.view, gpu.linear)),
                      slot(19, texture(regionalCover, gpu.linear)),
                      slot(20, texture(grass, gpu.repeat)),
                      slot(21, storage(laneTable)),
                      slot(23, texture(plots, gpu.linear)),
                      slot(22, texture(basins.coast, gpu.linear)),
                      slot(24, texture(basins.optics, gpu.linear)),
                      slot(28, storage(villages.cover)),
                      slot(30, storage(relief.grades))},
                     rear ? sizeof(RearFrame) : 0);
    };
    illumination(reflection, "mirror.comp", texture(mirrorZ, gpu.nearest), mirror, mirrorMips);
    illumination(surround, "panorama.comp", texture(lakeMask, gpu.linear), panorama, probeMips);
    illumination(rearWorld, "rear.comp", texture(aircraft.rearDepth, gpu.nearest),
                 aircraft.rearImage, nullptr);
    crestZ.create(gpu, size, VK_FORMAT_D32_SFLOAT,
                  VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    crests.graphics(gpu, "crests.vert", nullptr, {},
                    {scene, texture(filters.map, gpu.repeat),
                     slot(22, texture(basins.coast, gpu.linear)),
                     slot(24, texture(basins.optics, gpu.linear))});
    erosionCache.create(gpu, relief.heights, lakeMask, climate, relief.grades);
    shade.compute(gpu, "land.comp",
                  {scene,
                   texture(depth, gpu.nearest),
                   texture(sky.view, gpu.linear),
                   texture(relief.heights, gpu.linear),
                   output(hdr),
                   texture(shadow.field, gpu.repeat),
                   texture(climate, gpu.linear),
                   texture(rock, gpu.repeat),
                   texture(scatter, gpu.linear),
                   texture(through, gpu.linear),
                   texture(mirror, gpu.linear),
                   texture(filters.map, gpu.repeat),
                   texture(crestZ, gpu.nearest),
                   texture(lakeMask, gpu.linear),
                   texture(aircraft.map, gpu.nearest),
                   slot(15, texture(talus, gpu.repeat)),
                   slot(16, texture(strata, gpu.repeat)),
                   slot(17, texture(vegetation, gpu.linear)),
                   slot(20, texture(clouds.shade, gpu.repeat)),
                   slot(21, texture(clouds.view, gpu.linear)),
                   slot(22, texture(basins.coast, gpu.linear)),
                   slot(23, texture(regionalCover, gpu.linear)),
                   slot(24, texture(basins.optics, gpu.linear)),
                   slot(25, texture(grass, gpu.repeat)),
                   slot(26, storage(laneTable)),
                   slot(27, texture(plots, gpu.linear)),
                   slot(28, storage(villages.cover)),
                   slot(29, texture(erosionCache.atlas, gpu.repeat)),
                   slot(30, storage(relief.grades)),
                   slot(31, texture(forest.grove.view ? forest.grove : shadow.field, gpu.nearest))},
                  2 * sizeof(float));
    shore.create(gpu, scene, relief.heights, lakeMask, vegetation, rock, climate, shadow.field,
                 clouds.shade, scatter, through, depth, laneTable, relief.grades, &forest.atlas,
                 &plots, &villages.cover, &clouds.view);
    tufts.create(gpu, scene, field, relief.heights, lakeMask, vegetation, regionalCover, grass,
                 climate, shadow.field, clouds.shade, plots, laneTable, aircraft.map, scatter,
                 through, villages.cover, relief.grades);
    optics.create(gpu, hdr, final);
    for (auto &picture : recording) {
        picture.create(gpu, captureExtent(size), VK_FORMAT_R8G8B8A8_UNORM,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    }
    for (unsigned i = 0; i < 2; ++i) {
        footage[i].compute(gpu, "glasses.comp",
                           {texture(optics.history[i], gpu.linear), output(recording[i]),
                            texture(recording[i ^ 1], gpu.linear)},
                           sizeof(ResolveFrame));
        playback[i].compute(gpu, gpu.nativeBgra ? "playback.native.comp" : "playback.comp",
                            {texture(recording[i], gpu.linear), output(final)});
    }
    display.compute(gpu, gpu.nativeBgra ? "print.native.comp" : "print.comp",
                    {scene, texture(hdr, gpu.linear), output(final)});
}

int Renderer::record(VkCommandBuffer cmd, uint32_t frame, const Terrain &field, const Scene &state,
                     Frame *timer) {
    VkExtent2D size = hdr.extent;
    bool temporal = state.temporal && !state.surfaceMask;
    Camera camera = state.camera;
    if (temporal) {
        camera = optics.sampling.advance(size, camera, state.aircraft, state.light, state.time);
    } else {
        optics.sampling.reset();
    }
    auto source = sky.frame(camera, double(size.width) / size.height, state.light);
    optics.expose(frame, source, state.surfaceMask ? Sensor{} : state.sensor, state.time,
                  state.aircraft.visible && state.aircraft.cockpit);
    if (shadow.update(cmd, state.light.sun)) {
        measure(timer, "shadow");
    }
    if (clouds.update(cmd, state.light.sun, state.weather.cover)) {
        measure(timer, "cloudlight");
    }
    Plane plane = mirrorView(lakes, state.camera, double(size.width) / size.height);
    auto reflected = reflectionOf(state.camera);
    reflected.eye.z += 2 * plane.level;
    Uniforms data{
        source,
        relativeGrid(field, state.camera.eye),
        {float(state.time), float(state.surfaceMask), float(plane.level), float(plane.weight)},
        shadow.sweep.axis,
        reflected.lens(double(mirror.extent.width) / mirror.extent.height),
        waveInfo};
    water::phase(data.phase, state.camera.eye);
    if (state.aircraft.visible) {
        constexpr double inv = 1. / 15.75;
        V3 direction = unit(state.light.sun);
        V3 r = unit(cross(zenith, direction), east);
        data.wingCentre = pack(state.aircraft.centre - state.camera.eye, 1.);
        data.lightX = pack(r * inv, inv);
        data.lightY = pack(cross(direction, r) * (-inv));
    }
    data.regions = field.regions;
    data.weather = state.weather.phase(state.camera.eye, state.time);
    state.weather.lighting(sky, state.light.sun, data.cloudBeam, data.cloudDiffuse);
    V3 wind = state.wind.direction * state.wind.speed;
    V3 drift = state.gustOffset + wind * state.time;
    auto wrap = [](double t) { return float(t - 256. * std::floor(t / 256.)); };
    data.breeze = {float(wind.x), float(wind.y), wrap(drift.x), wrap(drift.y)};
    if (forest.prepare(cmd, frame, camera, data, !state.surfaceMask)) {
        measure(timer, "grove");
    }
    memcpy(static_cast<char *>(uniforms.ptr) + frame * sceneStride, &data, sizeof data);
    aircraft.cast(cmd, frame, state.camera, state.aircraft);
    if (state.aircraft.visible) {
        measure(timer, "hull shadow");
    }
    sky.draw(cmd, source);
    waterSky.draw(cmd, sky, source, plane.level);
    measure(timer, "sky");
    if (state.aircraft.visible && !state.surfaceMask) {
        panorama.transition(cmd, storeOnly);
        surround.bind(cmd, frame);
        run(cmd, panorama.extent);
        panorama.transition(cmd, sampled);
        measure(timer, "surround");
    }
    scatter.transition(cmd, storeOnly);
    through.transition(cmd, storeOnly);
    mist.bind(cmd, frame);
    run(cmd, scatter.extent);
    scatter.transition(cmd, sampled);
    through.transition(cmd, sampled);
    measure(timer, "mist");
    if (clouds.draw(cmd, frame, state.weather.cover)) {
        measure(timer, "clouds");
    }
    waves.transform(cmd, state.time);
    filters.update(cmd, frame, state.camera.eye, data.grid, state.wind, drift);
    if (state.camera.eye.z < 128.) {
        beginDrawing(cmd, nullptr, &crestZ, true);
        crests.bind(cmd, frame);
        vkCmdBindIndexBuffer(cmd, relief.indices.handle, 0, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, patchCells * patchCells * 6, 32 * 12, 0, 0, 0);
        vkCmdEndRendering(cmd);
    }
    if (!crestZ.use.stage || state.camera.eye.z < 128.) {
        crestZ.transition(cmd, sampled);
    }
    measure(timer, "waves");
    relief.draw(
        cmd, frame, field, mirrorZ, reflected,
        viewDensity(reflected, mirrorZ.extent.height, std::max(minDensity, .70 * state.density)),
        true, plane.level);
    mirrorZ.transition(cmd, sampled);
    mirror.transition(cmd, storeOnly);
    reflection.bind(cmd, frame);
    run(cmd, mirror.extent);
    mirror.transition(cmd, sampled);
    measure(timer, "mirror");
    MeshLimits mesh{};
    int n = relief.draw(cmd, frame, field, depth, camera,
                        viewDensity(camera, size.height, state.density), false, 0., &mesh);
    measure(timer, "depth");
    depth.transition(cmd, sampled);
    bool stones = !state.surfaceMask &&
                  shore.prepare(cmd, frame, field, relief.tiles, camera, size, mesh.density);
    if (stones) {
        measure(timer, "scree");
    }
    bool nearGrass = !state.surfaceMask && tufts.prepare(cmd, frame, field, camera, size);
    if (nearGrass) {
        measure(timer, "roots");
    }
    erosionCache.update(cmd, data.grid, mesh.clearanceSquared);
    hdr.transition(cmd, storeOnly);
    shade.bind(cmd, frame, &mesh);
    run(cmd, size);
    measure(timer, "land");
    if (stones) {
        shore.draw(cmd, frame, hdr, depth);
        measure(timer, "rocks");
    }
    if (nearGrass) {
        tufts.draw(cmd, frame, hdr, depth);
        measure(timer, "blades");
    }
    if (!state.surfaceMask &&
        villages.draw(cmd, frame, camera, hdr, depth, mesh.density, mesh.clearanceSquared)) {
        measure(timer, "villages");
    }
    if (!state.surfaceMask && forest.draw(cmd, frame, camera, hdr, depth, contactLakes)) {
        measure(timer, "forest");
    }
    if (!state.surfaceMask && state.aircraft.visible) {
        auto rear = rearProjection(state.camera, state.aircraft, size);
        if (rear.active()) {
            auto rect = rear.extent;
            auto lens = rear.camera.lens(double(rect.width) / rect.height);
            RearFrame rearData{
                lens,
                pack(rear.camera.eye - state.camera.eye),
                {1.f / rect.width, 1.f / rect.height, 2.f * lens.up.w / rect.height, 0}};
            // Select ground by reflected angular sample density, independently of
            // the main field of view. The source survey bounds useful refinement.
            double detail = viewDensity(rear.camera, rect.height, minDensity);
            relief.draw(cmd, frame, field, aircraft.rearDepth, rear.camera, detail, false, 0.,
                        nullptr, rect);
            aircraft.rearDepth.transition(cmd, sampled);
            aircraft.rearImage.transition(cmd, storeOnly);
            rearWorld.bind(cmd, frame, &rearData);
            run(cmd, rect);
            measure(timer, "rear world");
        }
        aircraft.draw(cmd, frame, state.camera, state.aircraft, hdr, depth, rear.active());
        measure(timer, "Wyvern");
    }
    hdr.transition(cmd, sampled);
    if (optics.measure(cmd, frame)) {
        measure(timer, "meter");
    }
    const bool capture = temporal && state.sensor.glasses;
    if (!capture) {
        predicting = false;
        prepareDisplay(cmd, frame, temporal ? optics.target() : display, temporal ? 3 : 2, final,
                       timer);
    }
    if (temporal) {
        const auto index = optics.write;
        optics.draw(cmd, frame, capture);
        if (capture) {
            // Lens, shutter and codec artifacts belong after temporal resolve.
            // Reuse the resolved history without ever feeding artifacts back.
            optics.history[index].transition(cmd, sampled);
            auto parameters = optics.sampling.data;
            if (!predicting) {
                parameters.filter.z = 1.f;
            }
            recording[index ^ 1].transition(cmd, sampled);
            recording[index].transition(cmd, storeOnly);
            footage[index].bind(cmd, frame, &parameters);
            run(cmd, recording[index].extent);
            predicting = true;
            recording[index].transition(cmd, sampled);
            prepareDisplay(cmd, frame, playback[index], 1, final, timer);
            playback[index].bind(cmd, frame);
            run(cmd, size);
        }
    } else {
        display.bind(cmd, frame);
        run(cmd, size);
    }
    measure(timer, temporal ? "resolve" : "print");
    return n;
}
} // namespace fly
