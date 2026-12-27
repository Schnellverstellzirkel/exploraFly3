#include "approach.hpp"
#include "site.hpp"
#include "traveler.hpp"
#include "glass.hpp"
#include "rotation.hpp"
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <zstd.h>

namespace fly {
namespace {
struct alignas(256) ExposureSample {
    Lens lens;
    F4 observer, bodyX, bodyY, bodyZ, sunlight, rotor, solarPlane;
    SolarPages::Layout layout;
};

static_assert(sizeof(ExposureSample) == 256);

struct GroundHeader {
    char magic[8];
    uint32_t nearSize, farSize, airfieldSize, airfieldLevels;
    float nearBounds[6], farBounds[6], airfieldBounds[4];
    float originElevation, reserved;
};

static_assert(sizeof(GroundHeader) == 96);

// Limit both the file and frame size before allocating. The DEM is a
// streaming zstd frame without a declared size. Its dimensions are fixed.
std::vector<uint8_t> readPack(const std::string &name, size_t limit, bool fixed = false) {
    std::ifstream file(name, std::ios::binary | std::ios::ate);
    const auto n = file.tellg();
    if (n <= 0 || size_t(n) > ZSTD_compressBound(limit)) {
        throw std::runtime_error("Missing or invalid " + name);
    }
    std::vector<uint8_t> packed(static_cast<size_t>(n));
    if (!file.seekg(0).read(reinterpret_cast<char *>(packed.data()), n)) {
        throw std::runtime_error("Short read of " + name);
    }
    auto size = fixed ? limit : ZSTD_getFrameContentSize(packed.data(), packed.size());
    if (!size || size > limit) {
        throw std::runtime_error("Invalid decompressed size of " + name);
    }
    std::vector<uint8_t> data(size);
    if (ZSTD_decompress(data.data(), data.size(), packed.data(), packed.size()) != size) {
        throw std::runtime_error("Corrupt " + name);
    }
    return data;
}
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
    constexpr uint32_t demSide = 1024, airSide = 1024, airLevels = 11;
    constexpr size_t demBytes = size_t(demSide) * demSide * sizeof(uint16_t);
    constexpr size_t airBytes = (4ull * airSide * airSide - 1) / 3 * 4;
    constexpr size_t rawBytes = sizeof(GroundHeader) + 2 * demBytes + airBytes;
    {
        auto raw = readPack("assets/kerrville.ground.zst", rawBytes, true);
        GroundHeader hdr{};
        std::memcpy(&hdr, raw.data(), sizeof(hdr));
        if (std::memcmp(hdr.magic, "EFKERR01", 8) != 0 || hdr.nearSize != demSide ||
            hdr.farSize != demSide || hdr.airfieldSize != airSide ||
            hdr.airfieldLevels != airLevels) {
            throw std::runtime_error("Unexpected Kerrville terrain pack header");
        }
        const uint8_t *cursor = raw.data() + sizeof(hdr);
        HeightSurvey local{{cursor, demBytes}, demSide, -1536, -1024, 3, -64, 256};
        HeightSurvey wide{{cursor + demBytes, demBytes}, demSide, -20480, -6000, 40, -192, 512};
        ground.build(wide, local, 220.f, .075f);
        groundPoints.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, ground.vertices.data(),
                            ground.vertices.size() * sizeof(HeightMesh::Vertex));
        groundFaces.upload(gpu,
                           VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                           ground.indices.data(), ground.indices.size() * sizeof(uint32_t));
        nearDem.upload(gpu, {demSide, demSide}, VK_FORMAT_R16_UNORM, cursor, demBytes, 1);
        cursor += demBytes;
        farDem.upload(gpu, {demSide, demSide}, VK_FORMAT_R16_UNORM, cursor, demBytes, 1);
        cursor += demBytes;
        airfield.upload(gpu, {airSide, airSide}, VK_FORMAT_R8G8B8A8_UNORM, cursor, airBytes,
                        airLevels);
    }

    parameters.create(gpu, sizeof(ExposureSample) * framesInFlight,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto vertices = traveler::interior();
    count = vertices.size();
    cockpit.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vertices.data(),
                   vertices.size() * sizeof(vertices.front()));
    auto site = buildSite(ground, readPack("assets/kerrville.props.zst", 1u << 20));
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
    land.graphics(gpu, "height_mesh.vert", nullptr,
                  {.depth = depth.format, .cull = VK_CULL_MODE_NONE},
                  {uniform(parameters, sizeof(ExposureSample)), storage(groundPoints)}, sizeof(F4));
    worldProps.graphics(gpu, "airfield_props.vert", "airfield_props.frag",
                        {imager.hdr.format, depth.format, VK_CULL_MODE_BACK_BIT},
                        {uniform(parameters, sizeof(ExposureSample)), storage(props), shadow,
                         slot(8, texture(sun.directory, gpu.nearest)),
                         slot(9, texture(sun.tiles, gpu.nearest))});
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
                    texture(airfield, gpu.linear), film, texture(depth, gpu.nearest), shadow});
}

ApproachView Approach::sample(double seconds, double compensation) const {
    // Hermite interpolation retains the registered 30 Hz poses exactly.
    // Angles in this take are continuous, including the unwrapped rotor.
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
    out.phase = read(12);
    out.sweepX = read(13);
    out.sweepY = read(14);
    out.radiansPerSecond = read(15);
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
        pack({std::remainder(view.phase + (recording ? 0. : 2. * pi * hz * seconds), pi),
              recording ? view.sweepX * sky.lens.right.w * (1575. / 960.) : 0.,
              recording ? view.sweepY * sky.lens.up.w * (1575. / 540.) : 0.},
             view.radiansPerSecond * sky.lens.offset.z),
        sun.plane,
        sun.layout};
    std::memcpy(static_cast<char *>(parameters.ptr) + slot * sizeof(sampleData), &sampleData,
                sizeof(sampleData));
    // The survey, exterior and cabin all compete for the same D32 sample.
    // Shade only the winning ground pixels and apply glass once on exit.
    woodland.prepare(cmd, slot);
    frame.mark("cull");
    beginDrawing(cmd, nullptr, &depth, true);
    land.bind(cmd, slot, &ground.lattice);
    vkCmdBindIndexBuffer(cmd, groundFaces.handle, 0, VK_INDEX_TYPE_UINT32);
    ground.visible(sampledView, double(size.width) / size.height,
                   [&](uint32_t first, uint32_t n) { vkCmdDrawIndexed(cmd, n, 1, first, 0, 0); });
    vkCmdEndRendering(cmd);
    frame.mark("terrain");
    beginDrawing(cmd, &imager.hdr, &depth, false, {}, true);
    if (craft.cockpit) {
        cabin.bind(cmd, slot);
        vkCmdDraw(cmd, count, 1, 0, 0);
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
