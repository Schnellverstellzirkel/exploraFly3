#include "approach.hpp"
#include "traveler.hpp"
#include "rotation.hpp"
#include <array>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <zstd.h>

namespace fly {
namespace {
struct alignas(256) ExposureSample {
    Lens lens;
    F4 observer, bodyX, bodyY, bodyZ, sunlight, rotor;
};

static_assert(sizeof(ExposureSample) == 256);

struct GroundHeader {
    char magic[8];
    uint32_t nearSize, farSize, airfieldSize, airfieldLevels;
    float nearBounds[6], farBounds[6], airfieldBounds[4];
    float originElevation, reserved;
};

static_assert(sizeof(GroundHeader) == 96);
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
    std::ifstream groundFile("assets/kerrville.ground.zst", std::ios::binary | std::ios::ate);
    if (!groundFile) {
        throw std::runtime_error("Missing Kerrville terrain pack assets/kerrville.ground.zst");
    }
    auto compressedSize = size_t(groundFile.tellg());
    groundFile.seekg(0);
    std::vector<uint8_t> compressed(compressedSize), raw(rawBytes);
    if (!groundFile.read(reinterpret_cast<char *>(compressed.data()), std::streamsize(compressedSize)) ||
        ZSTD_decompress(raw.data(), rawBytes, compressed.data(), compressedSize) != rawBytes) {
        throw std::runtime_error("Corrupt Kerrville terrain pack assets/kerrville.ground.zst");
    }
    GroundHeader hdr{};
    std::memcpy(&hdr, raw.data(), sizeof(hdr));
    if (std::memcmp(hdr.magic, "EFKERR01", 8) != 0 || hdr.nearSize != demSide ||
        hdr.farSize != demSide || hdr.airfieldSize != airSide || hdr.airfieldLevels != airLevels) {
        throw std::runtime_error("Unexpected Kerrville terrain pack header");
    }
    const uint8_t *cursor = raw.data() + sizeof(hdr);
    nearDem.upload(gpu, {demSide, demSide}, VK_FORMAT_R16_UNORM, cursor, demBytes, 1);
    cursor += demBytes;
    farDem.upload(gpu, {demSide, demSide}, VK_FORMAT_R16_UNORM, cursor, demBytes, 1);
    cursor += demBytes;
    airfield.upload(gpu, {airSide, airSide}, VK_FORMAT_R8G8B8A8_UNORM, cursor, airBytes, airLevels);

    parameters.create(gpu, sizeof(ExposureSample) * framesInFlight,
                      VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto vertices = traveler::interior();
    count = vertices.size();
    cockpit.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, vertices.data(),
                   vertices.size() * sizeof(vertices.front()));
    std::ifstream propFile("assets/kerrville.props.zst", std::ios::binary | std::ios::ate);
    if (propFile) {
        auto compBytes = size_t(propFile.tellg());
        propFile.seekg(0);
        std::vector<uint8_t> comp(compBytes);
        if (propFile.read(reinterpret_cast<char *>(comp.data()), std::streamsize(compBytes))) {
            unsigned long long rawSize = ZSTD_getFrameContentSize(comp.data(), compBytes);
            if (rawSize != ZSTD_CONTENTSIZE_ERROR && rawSize != ZSTD_CONTENTSIZE_UNKNOWN &&
                rawSize >= 12) {
                std::vector<uint8_t> propRaw(static_cast<size_t>(rawSize));
                if (ZSTD_decompress(propRaw.data(), propRaw.size(), comp.data(), compBytes) ==
                        rawSize &&
                    std::memcmp(propRaw.data(), "EFKPRP01", 8) == 0) {
                    uint32_t nVerts = 0;
                    std::memcpy(&nVerts, propRaw.data() + 8, sizeof(nVerts));
                    if (nVerts > 0 && size_t(12) + size_t(nVerts) * 48 == propRaw.size()) {
                        propCount = nVerts;
                        props.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, propRaw.data() + 12,
                                     size_t(nVerts) * 48);
                    }
                }
            }
        }
    }
    depth.create(gpu, imager.hdr.extent, VK_FORMAT_D32_SFLOAT,
                 VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
    if (propCount) {
        worldProps.graphics(gpu, "airfield_props.vert", "airfield_props.frag",
                            {imager.hdr.format, depth.format, VK_CULL_MODE_BACK_BIT},
                            {uniform(parameters, sizeof(ExposureSample)), storage(props)});
    }
    cabin.graphics(gpu, "traveler.vert", "traveler.frag",
                   {imager.hdr.format, depth.format, VK_CULL_MODE_NONE},
                   {uniform(parameters, sizeof(ExposureSample)), storage(cockpit)});
    runway.compute(gpu, "approach.comp",
                   {uniform(parameters, sizeof(ExposureSample)), output(imager.hdr),
                    texture(nearDem, gpu.linear), texture(farDem, gpu.linear),
                    texture(airfield, gpu.linear)});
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
    out.exposure *= std::exp2(compensation);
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
    Light light{unit({-.40, .90, .16}), view.exposure};
    const AirView &craft = view.cabin;
    auto sampledView = sensor.sampling.advance(size, view.camera, craft, light, seconds);
    SkyFrame sky{sampledView.lens(double(size.width) / size.height),
                 pack(light.sun),
                 {},
                 pack({}, light.exposure)};
    sensor.expose(slot, sky, {false, 0, .00031, 0, recording}, seconds, true);
    const auto &axis = craft.axes;
    V3 offset = axis.local(view.camera.eye - craft.centre);
    ExposureSample sampleData{
        sky.lens,
        pack(view.camera.eye - Point{}, seconds),
        pack(axis.right, offset.x),
        pack(axis.forward, offset.y),
        pack(axis.up, offset.z),
        sky.sun,
        pack({std::remainder(view.phase + (recording ? 0. : 2. * pi * hz * seconds), pi),
              recording ? view.sweepX * sky.lens.right.w * (1575. / 960.) : 0.,
              recording ? view.sweepY * sky.lens.up.w * (1575. / 540.) : 0.},
             view.radiansPerSecond * sky.lens.offset.z)};
    std::memcpy(static_cast<char *>(parameters.ptr) + slot * sizeof(sampleData), &sampleData,
                sizeof(sampleData));
    imager.hdr.transition(cmd, storeOnly);
    runway.bind(cmd, slot);
    vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    frame.mark("airport");
    if (propCount) {
        beginDrawing(cmd, &imager.hdr, &depth, true);
        worldProps.bind(cmd, slot);
        vkCmdDraw(cmd, propCount, 1, 0, 0);
        vkCmdEndRendering(cmd);
        frame.mark("props");
    }
    beginDrawing(cmd, &imager.hdr, &depth, true);
    cabin.bind(cmd, slot);
    vkCmdDraw(cmd, count, 1, 0, 0);
    vkCmdEndRendering(cmd);
    frame.mark("cabin");
    imager.resolve(cmd, slot, true, recording, {}, &frame, Projection::rectified);
}

} // namespace fly
