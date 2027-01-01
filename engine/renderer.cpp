#include "renderer.hpp"
#include "buffer_dependency.hpp"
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

struct LandPush {
    float density;
    float clearanceSquared;
    uint32_t tileCapacity;
    uint32_t flags;
};

static_assert(sizeof(LandPush) == 16);

void run(VkCommandBuffer cmd, VkExtent2D dims) {
    vkCmdDispatch(cmd, (dims.width + 7) / 8, (dims.height + 7) / 8, 1);
}
} // namespace

void Renderer::TerrainAir::create(const Gpu &gpu, const Renderer &r) {
    auto dims = r.relief.heights.extent;
    auto size = [&](uint32_t cells) {
        auto extent = [&](uint32_t n) { return cells * ((n + gridSide - 1) / gridSide); };
        return VkExtent2D{extent(dims.width), extent(dims.height)};
    };
    auto allocate = [&](Image &map, VkExtent2D extent, uint32_t slices = 1) {
        map.create(gpu, extent, VK_FORMAT_R16G16B16A16_SFLOAT,
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, slices);
    };
    allocate(boundary, size(64));
    allocate(sectors, {17, layers}, bearings);
    allocate(incident, size(32), layers);
    auto scene = uniform(r.uniforms, sceneStride);
    auto map = [&](const Image &image) { return texture(image, gpu.linear); };
    auto beam = map(r.sky.direct), bounce = map(r.sky.indirect);
    surface.compute(gpu, "air_boundary.comp",
                    {scene, map(r.relief.heights), texture(r.shadow.field, gpu.repeat),
                     map(r.climate), map(r.lakeMask), beam, output(boundary),
                     slot(14, map(r.vegetation))},
                    sizeof(Flux));
    integrate.compute(gpu, "air_sectors.comp", {scene, beam, bounce, output(sectors)});
    gather.compute(gpu, "air_incident.comp",
                   {scene, beam, bounce, map(boundary), map(sectors), output(incident)});
}

void Renderer::TerrainAir::update(VkCommandBuffer cmd, uint32_t frame, const Sky &sky, float sunZ) {
    Flux skyFlux;
    for (unsigned i = 0; i < skyFlux.size(); ++i) {
        skyFlux[i] = pack(sky.irradiance.atHeight(i, sunZ));
    }
    boundary.transition(cmd, storeOnly);
    surface.bind(cmd, frame, &skyFlux);
    run(cmd, boundary.extent);
    boundary.transition(cmd, sampled);
    sectors.transition(cmd, storeOnly);
    integrate.bind(cmd, frame);
    vkCmdDispatch(cmd, bearings, layers, 1);
    sectors.transition(cmd, sampled);
    incident.transition(cmd, storeOnly);
    gather.bind(cmd, frame);
    vkCmdDispatch(cmd, incident.extent.width / 8, incident.extent.height / 8, layers);
    incident.transition(cmd, sampled);
}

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
    loadMaterial(gpu, talus, "assets/talus.mat.zst", 2);
    Survey cover;
    cover.read(field);
    if (!cover.cells[unsigned(Region::olden)].empty()) {
        cover.observed = readCrowns();
    }
    loadRegionalCover(gpu, regionalCover, field);
    loadGrass(gpu, grass, &field, &cover);
    loadPlots(gpu, plots, field);
    loadLanes(gpu, laneTable, field);
    uploadLakes(gpu, lakeMask, lakes, field, &contactLakes);
    relief.create(gpu, field, &lakeMask, &cover, &contactLakes);
    contactLakes.cliffs = relief.outcrop.exposure;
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
    allocateSensor(gpu, size);
    uniforms.create(gpu, sceneStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto scene = uniform(uniforms, sceneStride);
    clouds.create(gpu);
    loadMaterial(gpu, paint, "assets/enamel.mat.zst");
    panorama.create(gpu, {256, 128}, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                        VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    4);
    aircraft.create(gpu, scene, sky.view, shadow.field, clouds.shade, paint, panorama,
                    relief.heights, lakeMask);
    wingMist.create(gpu, scene, depth, shadow.field, clouds, aircraft.map, panorama);
    VkExtent2D fogSize{96, 54};
    for (auto img : {&scatter, &through}) {
        img->create(gpu, fogSize, VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, 48);
    }
    VkExtent2D reflected = mirrorSize(size);
    mirrorZ.create(gpu, reflected, VK_FORMAT_D32_SFLOAT,
                   VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    mirror.create(gpu, reflected, VK_FORMAT_R16G16B16A16_SFLOAT,
                  VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 4);
    clouds.createViews(gpu, scene, size, reflected, &depth, &mirrorZ);
    villages.settle(gpu, field, contactLakes, cover);
    shore.settle(field, contactLakes, cover);
    cover.upload(gpu, vegetation);
    terrainAir.create(gpu, *this);
    mist.compute(gpu, "mist.comp",
                 {scene, texture(sky.direct, gpu.linear), texture(sky.indirect, gpu.linear),
                  texture(shadow.field, gpu.repeat), output(scatter), output(through),
                  texture(clouds.shade, gpu.repeat), texture(terrainAir.incident, gpu.linear)});
    strataCache.create(gpu, relief.heights, relief.grades, !field.grades.words.empty());
    erosionCache.create(gpu, relief.heights, lakeMask, climate, relief.grades);
    forest.create(gpu, field, scene, shadow.field, clouds.shade, scatter, through, clouds.view,
                  std::move(cover), erosionCache.ground, vegetation, depth, relief.heights);
    if (forest.substrate.influence.view) {
        understorey.create(gpu, scene, erosionCache.ground, lakeMask, climate, forest.grove, grass,
                           forest.substrate.fieldBinding(gpu, rock), laneTable, villages.cover);
    }
    villages.create(gpu, scene, shadow.field, clouds.shade, scatter, through,
                    forest.grove.view ? forest.grove : shadow.field, aircraft.map,
                    lanes::structures(field), &clouds.view);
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
                      slot(30, storage(relief.grades)),
                      slot(37, texture(relief.outcrop.charts.view ? relief.outcrop.charts : relief.heights, gpu.repeat)),
                      slot(38, texture(relief.ridge.depth.view ? relief.ridge.depth : shadow.field,
                                       gpu.nearest))},
                     rear ? sizeof(RearFrame) : (planar ? sizeof(float) : 0));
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
    auto alignUp = [](VkDeviceSize n, VkDeviceSize align) {
        return align ? (n + align - 1) / align * align : n;
    };
    const VkDeviceSize ssboAlign =
        std::max<VkDeviceSize>(256, gpu.properties.limits.minStorageBufferOffsetAlignment);
    landTileCapacity = std::max(138240u, ((size.width + 7) / 8) * ((size.height + 7) / 8));
    landIndirectStride = alignUp(80 * sizeof(uint32_t), ssboAlign);
    landTileStride = alignUp(tileBytes(landTileCapacity), ssboAlign);
    landIndirect.create(gpu, landIndirectStride * framesInFlight,
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT |
                            VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        false);
    landTiles.create(gpu, landTileStride * framesInFlight, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     false);
    auto tileBuf = storage(landTiles, landTileStride);
    landClassify.compute(gpu, "land_classify.comp",
                         {scene, texture(depth, gpu.nearest), texture(crestZ, gpu.nearest),
                          texture(lakeMask, gpu.linear), texture(hdr, gpu.nearest),
                          storage(landIndirect, landIndirectStride), tileBuf},
                         sizeof(LandPush));
    auto plantShadow =
        slot(35, texture(understorey.direct.view ? understorey.direct : shadow.field, gpu.nearest));
    auto branchShadow = slot(
        36, texture(forest.stand.depth.view ? forest.stand.depth : shadow.field, gpu.repeatNearest));
    landFoliage.compute(gpu, "land_foliage.comp",
                        {scene, slot(1, texture(depth, gpu.nearest)), slot(4, output(hdr)),
                         slot(5, texture(shadow.field, gpu.nearest)),
                         slot(8, texture(scatter, gpu.linear)),
                         slot(9, texture(through, gpu.linear)), slot(18, tileBuf),
                         slot(20, texture(clouds.shade, gpu.repeat)),
                         slot(21, texture(clouds.view, gpu.linear)), plantShadow, branchShadow},
                        sizeof(LandPush));
    landSky.compute(gpu, "land_sky.comp",
                    {scene,
                     slot(2, texture(sky.view, gpu.linear)),
                     slot(4, output(hdr)),
                     slot(8, texture(scatter, gpu.linear)),
                     slot(9, texture(through, gpu.linear)),
                     slot(18, tileBuf),
                     slot(20, texture(clouds.shade, gpu.repeat)),
                     slot(21, texture(clouds.view, gpu.linear))},
                    sizeof(LandPush));
    landWater.compute(gpu, "land_water.comp",
                      {scene,
                       slot(1, texture(depth, gpu.nearest)),
                       slot(2, texture(sky.view, gpu.linear)),
                       slot(4, output(hdr)),
                       slot(5, texture(shadow.field, gpu.repeat)),
                       slot(6, texture(climate, gpu.linear)),
                       slot(7, texture(rock, gpu.repeat)),
                       slot(8, texture(scatter, gpu.linear)),
                       slot(9, texture(through, gpu.linear)),
                       slot(10, texture(mirror, gpu.linear)),
                       slot(11, texture(filters.map, gpu.repeat)),
                       slot(12, texture(crestZ, gpu.nearest)),
                       slot(14, texture(aircraft.map, gpu.nearest)),
                       slot(18, tileBuf),
                       slot(20, texture(clouds.shade, gpu.repeat)),
                       slot(21, texture(clouds.view, gpu.linear)),
                       slot(22, texture(basins.coast, gpu.linear)),
                       slot(24, texture(basins.optics, gpu.linear))},
                      sizeof(LandPush));
    // The full and mixed terrain kernels execute the same material
    // functions. One schema prevents plants, roads and geology from
    // silently losing an input on one side of a tile boundary.
    const std::initializer_list<Binding> landInputs = {
        scene,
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
        slot(18, tileBuf),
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
        slot(39, output(strataCache.field)),
        slot(30, storage(relief.grades)),
        slot(37, texture(relief.outcrop.charts.view ? relief.outcrop.charts : relief.heights, gpu.repeat)),
        slot(38, texture(relief.ridge.depth.view ? relief.ridge.depth : shadow.field,
                         gpu.nearest)),
        slot(31, texture(forest.grove.view ? forest.grove : shadow.field, gpu.nearest)),
        forest.substrate.fieldBinding(gpu, rock),
        forest.substrate.grainBinding(gpu, rock),
        slot(34, texture(understorey.shade.view ? understorey.shade : rock, gpu.linear)),
        slot(35,
             texture(understorey.direct.view ? understorey.direct : shadow.field, gpu.nearest)),
        slot(36, texture(forest.stand.depth.view ? forest.stand.depth : shadow.field,
                         gpu.repeatNearest))};
    landTerrain.compute(gpu, "land_terrain.comp", landInputs, sizeof(LandPush));
    shade.compute(gpu, "land_mixed.comp", landInputs, sizeof(LandPush));
    shore.create(gpu, scene, relief.heights, lakeMask, vegetation, rock, climate, shadow.field,
                 clouds.shade, scatter, through, depth, laneTable, relief.grades, grass,
                 &forest.atlas, &plots, &villages.cover, &clouds.view, &crestZ, &strata,
                 &relief.outcrop);
    tufts.create(gpu, scene, field, erosionCache.ground, lakeMask, vegetation, regionalCover, grass,
                 strata, relief.grades, climate, shadow.field, clouds.shade, plots, laneTable,
                 aircraft.map, scatter, through, villages.cover,
                 slot(31, texture(forest.grove.view ? forest.grove : shadow.field, gpu.nearest)),
                 forest.substrate.fieldBinding(gpu, rock), plantShadow, branchShadow);
    createOptics(gpu);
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
                  state.aircraft.visible && state.aircraft.cockpit,
                  {.vision = !state.surfaceMask && !state.sensor.glasses &&
                             (state.sensor.automatic || state.sensor.lockedEye)});
    // The local clear-sky field moves only with the solar sweep. The view,
    // weather and lens size all change independently in the camera volume.
    if (shadow.update(cmd, state.light.sun) ||
        terrainAir.incident.use.layout == VK_IMAGE_LAYOUT_UNDEFINED) {
        terrainAir.update(cmd, frame, sky, source.sun.z);
        measure(timer, "shadow");
    }
    if (clouds.update(cmd, state.light.sun, state.weather.cover)) {
        measure(timer, "cloudlight");
    }
    Plane plane = mirrorView(lakes, state.camera, double(size.width) / size.height);
    auto reflected = waterReflection(state.camera, state.wind.speed);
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
        data.pilot = PilotFrame::encode(state.aircraft.pilot);
        data.pilot.eyes.w = aircraft.focusWeight(state.camera, state.aircraft, size.height);
        data.wingCentre = pack(state.aircraft.centre - state.camera.eye, 1.);
        data.lightX = pack(r * inv, inv);
        double scan = temporal && state.sensor.glasses ? Sensor::scanSeconds : 0.;
        data.lightY = pack(cross(direction, r) * (-inv), scan);
    }
    data.tilt = sky.irradiance.tilt(source);
    data.regions = field.regions;
    data.jointPages = relief.outcrop.directory;
    if (relief.ridge.update(cmd, frame, field, relief.tiles, state.camera,
                            double(size.width) / size.height, state.light.sun,
                            relief.outcrop, relief.instances, relief.indices, data.ridge)) {
        measure(timer, "ridge light");
    }
    data.weather = state.weather.phase(state.camera.eye, state.time);
    state.weather.lighting(sky, state.light.sun, data.cloudBeam, data.cloudDiffuse);
    V3 wind = state.wind.direction * state.wind.speed;
    V3 drift = state.gustOffset + wind * state.time;
    auto wrap = [](double t) { return float(t - 256. * std::floor(t / 256.)); };
    data.breeze = {float(wind.x), float(wind.y), wrap(drift.x), wrap(drift.y)};
    const bool onboard = state.aircraft.visible && state.aircraft.cockpit;
    if (forest.prepare(cmd, frame, camera, data, !state.surfaceMask,
                       onboard ? &state.aircraft.centre : nullptr)) {
        measure(timer, "grove");
    }
    if (forest.projectStand(cmd, frame, data, camera.eye, contactLakes)) {
        measure(timer, "branch shadow");
    }
    if (data.forestBed.w) {
        understorey.project(data, camera.eye);
    }
    memcpy(static_cast<char *>(uniforms.ptr) + frame * sceneStride, &data, sizeof data);
    aircraft.updateChart(cmd, frame, field.origin, state.camera, state.aircraft, state.time);
    aircraft.cast(cmd, frame, state.camera, state.aircraft, data.pilot.eyes.w);
    if (state.aircraft.visible) {
        measure(timer, "hull shadow");
    }
    const VkDeviceSize indirectOffset = frame * landIndirectStride;
    const VkDeviceSize tileOffset = frame * landTileStride;
    // Vulkan indirect dimensions. The 64-byte stride keeps the five
    // counters independent even for heavily mixed tiles.
    constexpr auto zeroCmds = [] {
        std::array<uint32_t, 80> commands{};
        for (int i = 0; i < 5; ++i) {
            commands[i * 16 + 1] = 1;
            commands[i * 16 + 2] = 1;
        }
        return commands;
    }();
    {
        VkBufferMemoryBarrier2 preBarriers[2]{
            {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
             VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                 updateStages,
             VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT,
             updateStages | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
             VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                 VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, landIndirect.handle, indirectOffset,
             sizeof(zeroCmds)},
            {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, landTiles.handle, tileOffset,
             landTileStride}};
        VkDependencyInfo preDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        preDep.bufferMemoryBarrierCount = 2;
        preDep.pBufferMemoryBarriers = preBarriers;
        vkCmdPipelineBarrier2(cmd, &preDep);
    }
    vkCmdUpdateBuffer(cmd, landIndirect.handle, indirectOffset, sizeof(zeroCmds), zeroCmds.data());
    bufferDependency(cmd, landIndirect, indirectOffset, sizeof(zeroCmds), updateStages,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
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
    const bool hasAircraft = state.aircraft.visible && !state.surfaceMask;
    if (hasAircraft) {
        aircraft.drawDepth(cmd, frame, state.camera, state.aircraft, depth);
    }
    MeshLimits mesh{};
    int n = relief.draw(cmd, frame, field, depth, camera,
                        viewDensity(camera, size.height, state.density), false, 0., &mesh, {},
                        !hasAircraft);
    strataCache.update(cmd, data.grid);
    const bool needMirror = plane.weight > 0.;
    MeshLimits mirrorMesh{};
    if (needMirror) {
        relief.draw(
            cmd, frame, field, mirrorZ, reflected,
            viewDensity(reflected, mirrorZ.extent.height, state.density),
            true, plane.level, &mirrorMesh);
    }
    measure(timer, "depth");
    depth.transition(cmd, sampled);
    if (needMirror || !mirrorZ.use.stage) {
        mirrorZ.transition(cmd, sampled);
    }
    if (clouds.draw(cmd, frame, state.weather.cover, needMirror)) {
        measure(timer, "clouds");
    }
    if (needMirror) {
        mirror.transition(cmd, storeOnly);
        reflection.bind(cmd, frame, &mirrorMesh.density);
        run(cmd, mirror.extent);
        mirror.transition(cmd, sampled);
        measure(timer, "mirror");
    } else if (!mirror.use.stage) {
        mirror.transition(cmd, sampled);
    }
    bool stones = !state.surfaceMask &&
                  shore.prepare(cmd, frame, field, relief.tiles, camera, size, mesh.density);
    if (stones) {
        measure(timer, "scree");
    }
    erosionCache.update(cmd, data.grid, mesh.clearanceSquared);
    bool brush =
        !state.surfaceMask && data.forestBed.w > 0.f && mesh.clearanceSquared < 35.f * 35.f;
    if (understorey.shade.view) {
        understorey.shade.transition(cmd, sampled);
        understorey.direct.transition(cmd, sampled);
    }
    if (brush) {
        understorey.prepare(cmd, frame, .5f * size.height / source.lens.up.w);
        measure(timer, "ground growth");
    }
    bool nearGrass = !state.surfaceMask && tufts.prepare(cmd, frame, field, camera, size);
    if (nearGrass) {
        measure(timer, "roots");
    }
    if (hasAircraft) {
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
            MeshLimits rearMesh{};
            relief.draw(cmd, frame, field, aircraft.rearDepth, rear.camera, detail, false, 0.,
                        &rearMesh, rect);
            rearData.image.w = rearMesh.density;
            aircraft.rearDepth.transition(cmd, sampled);
            aircraft.rearImage.transition(cmd, storeOnly);
            rearWorld.bind(cmd, frame, &rearData);
            run(cmd, rect);
            measure(timer, "rear world");
        }
        aircraft.drawOpaque(cmd, frame, state.camera, state.aircraft, hdr, depth, rear.active());
        measure(timer, "hull");
        depth.transition(cmd, sampled);
    }
    const bool branchesVisible =
        !state.surfaceMask &&
        forest.drawBranches(cmd, frame, camera, hdr, depth, contactLakes, !hasAircraft);
    if (brush) {
        understorey.draw(cmd, frame, hdr, depth, !hasAircraft && !branchesVisible);
    }
    bool foliage = branchesVisible || brush;
    if (foliage) {
        measure(timer, "forest");
        depth.transition(cmd, sampled);
    }
    if (hdr.use.layout != sampled.layout) {
        hdr.transition(cmd, sampled);
    }
    LandPush landPush{mesh.density, mesh.clearanceSquared, landTileCapacity,
                      (hasAircraft ? 1u : 0u) | (foliage ? 2u : 0u)};
    landClassify.bind(cmd, frame, &landPush);
    run(cmd, size);
    {
        VkImageMemoryBarrier2 hdrToStore{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
        hdrToStore.srcStageMask = hdr.use.stage;
        hdrToStore.srcAccessMask = hdr.use.access;
        hdrToStore.dstStageMask = storeOnly.stage;
        // Visible branch pixels still carry their two light responses.
        hdrToStore.dstAccessMask = storeOnly.access | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        hdrToStore.oldLayout = hdr.use.layout;
        hdrToStore.newLayout = storeOnly.layout;
        hdrToStore.srcQueueFamilyIndex = hdrToStore.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        hdrToStore.image = hdr.handle;
        hdrToStore.subresourceRange = hdr.range;
        hdr.use = storeOnly;
        hdr.use.access = hdrToStore.dstAccessMask;
        VkBufferMemoryBarrier2 postBarriers[2]{
            {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT, VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, landIndirect.handle, indirectOffset,
             sizeof(zeroCmds)},
            {VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2, nullptr,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
             VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT,
             VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, landTiles.handle, tileOffset,
             landTileStride}};
        VkDependencyInfo postDep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        postDep.imageMemoryBarrierCount = 1;
        postDep.pImageMemoryBarriers = &hdrToStore;
        postDep.bufferMemoryBarrierCount = 2;
        postDep.pBufferMemoryBarriers = postBarriers;
        vkCmdPipelineBarrier2(cmd, &postDep);
    }
    if (foliage) {
        landFoliage.bind(cmd, frame, &landPush);
        vkCmdDispatchIndirect(cmd, landIndirect.handle, indirectOffset + 4 * 64);
        hdr.transition(cmd, storeOnly);
        measure(timer, "forest");
    }
    landSky.bind(cmd, frame, &landPush);
    vkCmdDispatchIndirect(cmd, landIndirect.handle, indirectOffset + 0 * 64);
    hdr.transition(cmd, storeOnly);
    landWater.bind(cmd, frame, &landPush);
    vkCmdDispatchIndirect(cmd, landIndirect.handle, indirectOffset + 1 * 64);
    hdr.transition(cmd, storeOnly);
    landTerrain.bind(cmd, frame, &landPush);
    vkCmdDispatchIndirect(cmd, landIndirect.handle, indirectOffset + 2 * 64);
    hdr.transition(cmd, storeOnly);
    shade.bind(cmd, frame, &landPush);
    vkCmdDispatchIndirect(cmd, landIndirect.handle, indirectOffset + 3 * 64);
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
    if (!state.surfaceMask &&
        forest.drawCanopy(cmd, frame, hdr, depth, mesh.density, mesh.clearanceSquared)) {
        measure(timer, "forest");
    }
    if (hasAircraft) {
        // Leave room for both transparency passes, exposure, resolve,
        // overlays and presentation or readback on the busiest frames.
        if (wingMist.draw(cmd, frame, state, hdr, depth) && timer &&
            timer->report.count + 7 <= maxMarks) {
            measure(timer, "vapor");
        }
        aircraft.drawTranslucent(cmd, frame, state.camera, state.aircraft, hdr, depth, timer);
    }
    resolve(cmd, frame, temporal, state.sensor.glasses, display, timer);
    return n;
}
} // namespace fly
