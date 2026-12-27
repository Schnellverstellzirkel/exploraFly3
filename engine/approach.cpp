#include "approach.hpp"
#include "site.hpp"
#include "markings.hpp"
#include "airfield_survey.hpp"
#include "traveler.hpp"
#include "glass.hpp"
#include "windscreen.hpp"
#include "rotation.hpp"
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "read_pack.hpp"

namespace fly {
namespace {
struct alignas(256) ExposureSample {
    Lens lens;
    F4 observer, bodyX, bodyY, bodyZ, sunlight, rotor, solarPlane;
    SolarPages::Layout layout;
    F4 nearBounds, coverBounds;
};

static_assert(sizeof(ExposureSample) == 256);

} // namespace

void Approach::create(const Gpu &gpu, CameraPipeline &imager) {
    std::ifstream file("assets/kerrville.track", std::ios::binary);
    if (!file.read(reinterpret_cast<char *>(path.data()), sizeof(path)) || file.peek() != EOF) {
        throw std::runtime_error("Missing or incomplete Kerrville motion track");
    }
    for (const auto &key : path) {
        for (float c : key) {
            if (!std::isfinite(c) || std::abs(c) > 4096.f) {
                throw std::runtime_error("Invalid Kerrville motion track");
            }
        }
    }
    {
        auto raw = readPack("assets/kerrville.ground.zst", AirfieldSurvey::bytes, true);
        AirfieldSurvey survey(raw);
        auto local = survey.local(), wide = survey.wide();
        nearBounds = survey.nearDomain();
        coverBounds = survey.coverDomain();
        RoadNetwork network(readPack("assets/kerrville.roads.zst", 1u << 20), coverBounds);
        std::vector<uint32_t> render;
        ground.build(wide, local, 220.f, .075f, network.contacts(), &render);
        auto grid = network.grid();
        roads.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, grid.data(),
                     grid.size() * sizeof(uint32_t));
        decks = std::move(network.decks);
        auto strokes = prepareMarkings(readPack("assets/kerrville.paint.zst", 1u << 16));
        markings.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, strokes.data(),
                        strokes.size() * sizeof(F4));
        auto packed = ground.pack(render);
        groundPoints.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, packed.vertices.data(),
                            packed.vertices.size() * sizeof(HeightMesh::Vertex));
        groundFaces.upload(gpu,
                           VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                           packed.directory.data(), ground.indexOffset(), packed.indices.data(),
                           packed.indices.size() * sizeof(uint16_t));
        nearDem.upload(gpu, {AirfieldSurvey::localSide, AirfieldSurvey::localSide},
                       VK_FORMAT_R16_UNORM, local.data.data(), local.data.size(), 1);
        farDem.upload(gpu, {AirfieldSurvey::farSide, AirfieldSurvey::farSide}, VK_FORMAT_R16_UNORM,
                      wide.data.data(), wide.data.size(), 1);
        airfield.upload(gpu, {AirfieldSurvey::coverSide, AirfieldSurvey::coverSide},
                        VK_FORMAT_R8G8B8A8_UNORM, survey.materials.data(), survey.materials.size(),
                        AirfieldSurvey::levels);
    }

    parameters.create(gpu, sizeof(ExposureSample) * framesInFlight,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto mesh = traveler::interior();
    count = mesh.indices.size();
    firstIndex = mesh.vertices.size() * sizeof(traveler::Vertex);
    cockpit.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
                   mesh.vertices.data(), firstIndex, mesh.indices.data(),
                   mesh.indices.size() * sizeof(uint16_t));
    auto site = buildSite(ground, readPack("assets/kerrville.props.zst", 1u << 20), decks);
    propCount = site.firstThin;
    thinCount = site.vertices.size() - propCount;
    props.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, site.vertices.data(),
                 site.vertices.size() * sizeof(SiteVertex));
    depth.create(gpu, imager.hdr.extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
    sun.allocate(gpu, {-.40, .90, .16}, {0, 1024, 0}, 4608., 4096);
    auto shadow = slot(7, texture(sun.surface, gpu.nearest));
    auto crowns = woodland.create(gpu, uniform(parameters, sizeof(ExposureSample)), shadow,
                                  {imager.hdr.format, depth.format}, imager.hdr.extent, ground,
                                  readPack("assets/kerrville.stand.zst", 9u << 20));
    sun.capture(gpu, ground, groundPoints, groundFaces, props, {site.vertices.data(), propCount},
                woodland, crowns);
    GlassWear(0x15df20).upload(gpu, glass);
    auto film = slot(5, texture(glass, gpu.repeat));
    windscreen::prepare(gpu, screen, windscreen::traveler::support);
    land.graphics(gpu, "height_mesh.vert", nullptr,
                  {.depth = depth.format, .cull = VK_CULL_MODE_NONE},
                  {uniform(parameters, sizeof(ExposureSample)), storage(groundPoints)}, sizeof(F4));
    worldProps.graphics(gpu, "airfield_props.vert", "airfield_props.frag",
                        {imager.hdr.format, depth.format, VK_CULL_MODE_BACK_BIT},
                        {uniform(parameters, sizeof(ExposureSample)), storage(props), shadow,
                         slot(8, texture(sun.directory, gpu.nearest)),
                         slot(9, texture(sun.tiles, gpu.nearest)), slot(10, storage(roads))});
    wire.graphics(gpu, "airfield_props.vert", "wire.frag",
                  {.color = imager.hdr.format,
                   .depth = depth.format,
                   .writeDepth = false,
                   .blend = true,
                   .accumulateCoverage = true},
                  {uniform(parameters, sizeof(ExposureSample)), storage(props)});
    cabin.graphics(gpu, "traveler.vert", "traveler.frag",
                   {imager.hdr.format, depth.format, VK_CULL_MODE_NONE},
                   {uniform(parameters, sizeof(ExposureSample)), storage(cockpit), film});
    runway.compute(gpu, "approach.comp",
                   {uniform(parameters, sizeof(ExposureSample)), output(imager.hdr),
                    texture(nearDem, gpu.linear), texture(farDem, gpu.linear),
                    texture(airfield, gpu.linear), film, texture(depth, gpu.nearest), shadow,
                    slot(8, texture(sun.directory, gpu.nearest)),
                    slot(9, texture(sun.tiles, gpu.nearest)), slot(10, storage(roads)),
                    slot(11, texture(screen, gpu.linear)), slot(12, storage(markings))});
}

ApproachView Approach::sample(double seconds, double compensation) const {
    // Hermite interpolation retains the registered 30 Hz poses exactly.
    // A 30 Hz sample cannot resolve whole revolutions. Restore the
    // missing turn here, so every refresh rate and lens sees one shaft.
    double time = std::clamp(seconds * hz, 0., samples - 1.);
    int i = std::min(int(time), samples - 2);
    double t = time - i;
    auto read = [&](unsigned channel) {
        double b = path[i][channel], c = path[i + 1][channel];
        double m = i ? .5 * (c - path[i - 1][channel]) : c - b;
        double n = i + 2 < samples ? .5 * (path[i + 2][channel] - b) : c - b;
        return b + t * (m + t * (3. * (c - b) - 2. * m - n + t * (m + n - 2. * (c - b))));
    };
    ApproachView out;
    out.compensation = compensation;
    auto axes = orientation(read(3), read(4), read(5));
    out.camera = {{read(0), read(1), read(2)}, axes, 2. * std::atan(540. / 1575.), .025};
    // Survey solves give the transform from the reference cabin to
    // the instantaneous eye, in right/down/forward coordinates.
    auto relative = spin({read(6), read(8), -read(7)}).axes();
    V3 offset = axes.world({read(9), read(11), -read(10)});
    out.cabin = {
        true,
        true,
        out.camera.eye + offset,
        {axes.world(relative.right), axes.world(relative.forward), axes.world(relative.up)}};
    out.phase = read(12) + 2. * pi * time;
    out.sweepX = read(13);
    out.sweepY = read(14);
    out.radiansPerSecond = read(15);
    if (seconds * hz > samples - 1.) {
        out.phase += (seconds - time / hz) * out.radiansPerSecond;
    }
    return out;
}

void Approach::record(Frame &frame, CameraPipeline &imager, const ApproachView &view,
                      double seconds, bool recording) {
    auto cmd = frame.cmd;
    auto slot = frame.index;
    auto size = imager.hdr.extent;
    auto &sensor = imager.optics;
    Light light{sun.sun, 12.};
    const AirView &craft = view.cabin;
    auto sampledView = sensor.sampling.advance(size, view.camera, craft, light, seconds);
    SkyFrame sky{sampledView.lens(double(size.width) / size.height),
                 pack(light.sun),
                 {},
                 pack({}, light.exposure)};
    // The daylight recording uses a fixed lens and a short exposure. Use the
    // rendered scene to set gain, including during free look and after seeks.
    if (sensor.sampling.cut()) {
        sensor.prime();
    }
    constexpr MeterProfile profile{.key = .436, .weight = .60, .fixedFocus = true};
    sensor.expose(slot, sky, {true, view.compensation, .00031, 0, recording}, seconds, true,
                  profile);
    const auto &axis = craft.axes;
    V3 offset = axis.local(view.camera.eye - craft.centre);
    ExposureSample sampleData{
        sky.lens,
        pack(view.camera.eye - Point{}, seconds),
        pack(axis.right, offset.x),
        pack(axis.forward, offset.y),
        pack(axis.up, offset.z),
        pack(light.sun, craft.cockpit ? 1. : 0.),
        pack({std::remainder(view.phase, pi),
              recording ? view.sweepX * (1575. / 1920.) : 0.,
              recording ? view.sweepY * (1575. / 1080.) : 0.},
             view.radiansPerSecond * sky.lens.offset.z),
        sun.plane,
        sun.layout,
        nearBounds,
        coverBounds};
    std::memcpy(static_cast<char *>(parameters.ptr) + slot * sizeof(sampleData), &sampleData,
                sizeof(sampleData));
    // The survey, exterior and cabin all compete for the same D32 sample.
    // Shade only the winning ground pixels and apply glass once on exit.
    woodland.prepare(cmd, slot);
    frame.mark("cull");
    beginDrawing(cmd, nullptr, &depth, true);
    land.bind(cmd, slot, &ground.lattice);
    vkCmdBindIndexBuffer(cmd, groundFaces.handle, ground.indexOffset(), VK_INDEX_TYPE_UINT16);
    ground.visible(
        sampledView, double(size.width) / size.height,
        [&](uint32_t first, uint32_t n, uint32_t base) {
            vkCmdDrawIndexed(cmd, n, 1, first, base, 0);
        },
        size.height);
    vkCmdEndRendering(cmd);
    frame.mark("terrain");
    beginDrawing(cmd, &imager.hdr, &depth, false, {}, true);
    if (craft.cockpit) {
        cabin.bind(cmd, slot);
        vkCmdBindIndexBuffer(cmd, cockpit.handle, firstIndex, VK_INDEX_TYPE_UINT16);
        vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
    }
    frame.mark("cabin");
    worldProps.bind(cmd, slot);
    vkCmdDraw(cmd, propCount, 1, 0, 0);
    frame.mark("props");
    woodland.draw(cmd, slot);
    frame.mark("trees");
    wire.bind(cmd, slot);
    vkCmdDraw(cmd, thinCount, 1, propCount, 0);
    vkCmdEndRendering(cmd);
    frame.mark("wire");
    depth.transition(cmd, sampled);
    imager.hdr.transition(
        cmd, {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT});
    runway.bind(cmd, slot);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    frame.mark("airport");
    imager.resolve(cmd, slot, true, recording, {}, &frame, Projection::rectified);
}

} // namespace fly
