#include "approach.hpp"
#include "site.hpp"
#include "markings.hpp"
#include "airfield_survey.hpp"
#include "traveler.hpp"
#include "wing.hpp"
#include "glass.hpp"
#include "windscreen.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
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

struct Instruments {
    F4 flight; // equivalent airspeed (m/s), MSL (m), climb (m/s), shaft rpm
    F4 aim;
};

} // namespace

void Approach::create(const Gpu &gpu, CameraPipeline &imager) {
    std::vector<uint8_t> regional;
    {
        auto survey = AirfieldSurvey::load();
        elevation = survey.header.originElevation;
        auto local = survey.local(), wide = survey.wide();
        nearBounds = survey.nearDomain();
        coverBounds = survey.coverDomain();
        RoadNetwork network(readPack("assets/kerrville.roads.zst", 1u << 20), coverBounds);
        std::vector<uint32_t> render;
        ground.build(wide, local, 220.f, .075f, network.contacts(), &render);
        auto grid = network.grid();
        roads.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, grid.data(),
                     grid.size() * sizeof(uint32_t));
        vehicles.traffic.build(network, ground);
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
        farDem.upload(gpu, {survey.header.farSize, survey.header.farSize}, VK_FORMAT_R16_UNORM,
                      wide.data.data(), wide.data.size(), 1);
        airfield.upload(gpu, {AirfieldSurvey::coverSide, AirfieldSurvey::coverSide},
                        VK_FORMAT_R8G8B8A8_UNORM, survey.materials.data(), survey.materials.size(),
                        AirfieldSurvey::levels);
        valley.upload(gpu, {AirfieldSurvey::valleySide, AirfieldSurvey::valleySide},
                      VK_FORMAT_R8G8B8A8_UNORM, survey.valley.data(), survey.valley.size(),
                      AirfieldSurvey::valleyLevels);
        regional = std::move(survey.valley);
    }

    parameters.create(gpu, sizeof(ExposureSample) * framesInFlight,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto mesh = traveler::interior();
    count = mesh.indices.size();
    cabinBatches = std::move(mesh.batches);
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
    // Solar bearing and elevation from the blade shadows on the cowling and coaming.
    sun.allocate(gpu, {-.34, .90, .39}, {0, 1024, 0}, 4608., 4096);
    auto shadow = slot(7, texture(sun.surface, gpu.nearest));
    auto crowns = woodland.create(gpu, uniform(parameters, sizeof(ExposureSample)), shadow,
                                  {imager.hdr.format, depth.format}, imager.hdr.extent, ground,
                                  sun.sun, sun.plane,
                                  readPack("assets/kerrville.stand.zst", 9u << 20), regional);
    sun.capture(gpu, ground, groundPoints, groundFaces, props, site, woodland, crowns);
    GlassWear(0x15df20).upload(gpu, glass);
    auto film = slot(5, texture(glass, gpu.repeat));
    windscreen::prepare(gpu, screen, windscreen::traveler::support);
    land.graphics(gpu, "height_mesh.vert", nullptr,
                  {.depth = depth.format, .cull = VK_CULL_MODE_NONE},
                  {uniform(parameters, sizeof(ExposureSample)), storage(groundPoints)}, sizeof(F4));
    vehicles.create(gpu, uniform(parameters, sizeof(ExposureSample)), imager.hdr.format, depth, sun);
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
                   {uniform(parameters, sizeof(ExposureSample)), storage(cockpit), film},
                   sizeof(Instruments));
    runway.compute(gpu, "approach.comp",
                   {uniform(parameters, sizeof(ExposureSample)), output(imager.hdr),
                    texture(nearDem, gpu.linear), texture(farDem, gpu.linear),
                    texture(airfield, gpu.linear), film, texture(depth, gpu.nearest), shadow,
                    slot(8, texture(sun.directory, gpu.nearest)),
                    slot(9, texture(sun.tiles, gpu.nearest)), slot(10, storage(roads)),
                    slot(11, texture(screen, gpu.linear)), slot(12, storage(markings)),
                    slot(13, texture(valley, gpu.linear)), slot(14, storage(woodland.stems))},
                   sizeof(ResolveFrame));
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
    const MeterProfile profile{
        .key = .436, .weight = .60, .fixedFocus = true, .vision = !recording};
    // Metered gain blends incident and reflected light in stops. Let
    // shutter duration follow the reflected estimate before that blend,
    // with one stop of headroom either side of the daylight exposure.
    // On a cut or switch from unaided vision, discard the previous reading.
    double shutter = 0.;
    if (recording) {
        const bool start = sensor.sampling.cut() || sensor.sampling.data.sensor.w >= 0.f;
        if (start) {
            sensor.prime();
        }
        const double incident = light.exposure * std::exp2(view.compensation);
        const double ratio = start ? 1. : sensor.exposure.gain / incident;
        shutter = .00031 * std::clamp(std::pow(ratio, 1. / profile.weight), .5, 2.);
    }
    sensor.expose(slot, sky, {true, view.compensation, shutter, 0, recording}, seconds, true,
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
        // Use the aeroplane's motion even when the head moves. The measured
        // path, like the propeller load estimate, assumes still air.
        double height = elevation + view.body().centre.z;
        double speed = fly::length(view.velocity) * std::sqrt(airDensity(height) / 1.225);
        Instruments panel{
            pack({speed, height, view.velocity.z}, view.radiansPerSecond * (30. / pi)), view.aim};
        cabin.bind(cmd, slot, &panel);
        vkCmdBindIndexBuffer(cmd, cockpit.handle, firstIndex, VK_INDEX_TYPE_UINT16);
        traveler::visible(cabinBatches, sampledView, double(size.width) / size.height, axis, offset,
                          [&](uint32_t first, uint32_t n) {
                              vkCmdDrawIndexed(cmd, n, 1, first, 0, 0);
                          });
    }
    frame.mark("cabin");
    worldProps.bind(cmd, slot);
    vkCmdDraw(cmd, propCount, 1, 0, 0);
    frame.mark("props");
    vehicles.draw(cmd, slot, sampledView.eye, sky.lens, seconds, ground, decks);
    frame.mark("traffic");
    woodland.draw(cmd, slot);
    frame.mark("trees");
    wire.bind(cmd, slot);
    vkCmdDraw(cmd, thinCount, 1, propCount, 0);
    vkCmdEndRendering(cmd);
    frame.mark("wire");
    depth.transition(cmd, sampled);
    vehicles.shade(cmd, slot, imager.hdr);
    frame.mark("contacts");
    imager.hdr.transition(
        cmd, {VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
              VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT});
    // The thin glass layer and its background reach the same sensor
    // row from different positions. Share the two rigid transforms
    // without changing the survey's uniform layout.
    auto plate = sensor.sampling.data;
    if (!recording || !imager.predicting || plate.filter.z >= 1.f) {
        plate.sensor.z = 0.f;
    }
    const auto delivery = CameraPipeline::captureExtent(size);
    float width = float(size.width), height = float(size.height);
    plate.filter = {width, height, float(delivery.width) / width, float(delivery.height) / height};
    runway.bind(cmd, slot, &plate);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    frame.mark("airport");
    imager.resolve(cmd, slot, true, recording, {}, &frame, Projection::rectified);
}

} // namespace fly
