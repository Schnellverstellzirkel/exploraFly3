#include "views.hpp"
#include "scene.hpp"
#include "png.hpp"
#include "flight.hpp"
#include "mount.hpp"
#include <array>
#include <charconv>
#include <cstdio>
#include <fstream>
#include <numeric>
#include <string>

namespace {
using namespace fly;

struct Sample {
    F4 hdr, surface, air, trans, beam, diffuse, normal, context;
};

static_assert(sizeof(Sample) == 128);

struct Probe : Renderer {
    struct Request {
        MeshLimits mesh;
        uint32_t step, material;
    };

    Buffer report, histogram;
    Pass replay, metering;
    uint32_t step{1}, material{};

    void attach(const Gpu &gpu, VkExtent2D size) {
        size_t bytes = sizeof(Sample) * (size.width / step) * (size.height / step);
        if (bytes > 128ull << 20) {
            throw std::runtime_error("Use the original reference dimensions");
        }
        report.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        histogram.create(gpu, sizeof(LightMeter::Histogram), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                         true);
        metering.compute(gpu, "optics_meter.comp", {texture(hdr, gpu.linear), storage(histogram)},
                         sizeof(MeterRequest));
        auto scene = uniform(uniforms, sceneStride);
#include "color-bindings.inc"
    }

    void replayFrame(VkCommandBuffer cmd, float reference, const Terrain &field,
                     const Scene &scene) {
        // Re-evaluate the exact terrain and water inputs of frame zero.
        // Closer geometry can update depth after the terrain pass. The
        // difference against original HDR is retained to flag those pixels.
        depth.transition(cmd, sampled);
        Request push{{}, step, material};
        std::vector<Patch> patches(maxPatches);
        auto size = hdr.extent;
        auto &camera = scene.camera;
        relief.tiles.select(field, camera, double(size.width) / size.height,
                            viewDensity(camera, size.height, scene.density),
                            relief.tiles.clearance2(field, camera.eye), patches, true, &push.mesh);
        replay.bind(cmd, 0, &push);
        vkCmdDispatch(cmd, (hdr.extent.width / step + 7) / 8, (hdr.extent.height / step + 7) / 8,
                      1);
        MeterRequest request{reference, 0};
        metering.bind(cmd, 0, &request);
        vkCmdDispatch(cmd, 1, 1, 1);
        VkMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo fence{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        fence.memoryBarrierCount = 1;
        fence.pMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(cmd, &fence);
    }
};

Exposure endpoint(Probe &probe, LightMeter &meter, const SkyFrame &source) {
    auto bins = static_cast<const LightMeter::Histogram *>(probe.histogram.ptr);
    if (std::accumulate(bins->begin(), bins->end(), 0u) != 2048u * 1024u) {
        throw std::runtime_error("Unexpected meter histogram mass");
    }
    return meter.advance(source, Sensor{true}, bins, -1.);
}

void series(const Gpu &gpu, Probe &probe, const Terrain &field, const View &view,
            const std::string &name, const std::string &base) {
    std::ifstream input(name);
    std::ofstream out(base + ".f32", std::ios::binary);
    auto size = view.extent;
    std::printf("width %u height %u stride %u\n", size.width, size.height, probe.step);
    double az, el, cover, offset;
    size_t i = 0;
    while (input >> az >> el >> cover >> offset) {
        auto scene = view.scene;
        scene.light.sun = orientation(rad(az), rad(el)).forward;
        scene.weather.cover = cover;
        scene.weather.offset += scene.weather.wind * offset;
        auto source = probe.sky.frame(scene.camera, double(size.width) / size.height, scene.light);
        LightMeter meter;
        meter.advance(source, Sensor{true}, nullptr, -1.);
        auto cmd = gpu.begin();
        probe.record(cmd, 0, field, scene);
        probe.replayFrame(cmd, float(meter.reference), field, scene);
        gpu.finish(cmd);
        out.write(static_cast<const char *>(probe.report.ptr), std::streamsize(probe.report.size));
        auto exposure = endpoint(probe, meter, source);
        std::printf("sample %zu %.7f %.7f %.7f %.7f %.9f %.9f\n", i++, az, el, cover, offset,
                    exposure.gain, exposure.compression);
    }
    out.close();
    if (!input.eof() || !i || !out) {
        throw std::runtime_error("Failed to read control table or write series");
    }
    std::printf("Terrain adapted from © Kartverket under CC BY 4.0\n");
}

double number(std::string_view input) {
    double value{};
    auto end = input.data() + input.size();
    auto [p, ec] = std::from_chars(input.data(), end, value);
    if (p != end || ec != std::errc{} || !std::isfinite(value)) {
        throw std::runtime_error("Invalid control value");
    }
    return value;
}

void report(const char *label, F4 v) {
    std::printf("%s %.9g %.9g %.9g %.9g\n", label, v.x, v.y, v.z, v.w);
}

void seat(Scene &scene, double yaw, double pitch, double bank) {
    // Keep the landscape comparison camera fixed. Match the body using
    // the same trim inversion as research/bankview/view.cpp.
    auto rig = mount(Mount::cockpit);
    auto pose = attitude(rad(yaw), rad(pitch), rad(bank));
    auto centre = scene.camera.eye - pose * rig.position;
    double alpha = 0;
    for (int i = 0; i < 12; ++i) {
        Axes path = (pose * spin(east * -alpha)).axes();
        auto f = path.forward;
        auto state = launch(centre, std::atan2(f.x, f.y), std::asin(f.z),
                            std::atan2(-path.right.z, path.up.z));
        if (norm2((state.pose.inverse() * pose).vector()) < 1.e-20) {
            scene.aircraft = airView(state, true);
            scene.camera.nearPlane = rig.nearPlane;
            return;
        }
        alpha = state.alpha;
    }
    throw std::runtime_error("Body trim failed");
}
} // namespace

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc < 3) {
        throw std::runtime_error(
            "color-probe VIEW OUTBASE [--cover fraction] [--shift seconds] "
            "[--sun azimuth elevation] [--series camera-table] "
            "[--cockpit heading pitch bank] [--material|--visibility|--support] [--terrain] "
            "[--stride N] "
            "[--look x y z heading pitch roll sunAz sunEl fov width density exposure height]");
    }
    auto view = reference(argv[1]);
    std::string base = argv[2];
    auto &scene = view.scene;
    scene.temporal = false;
    scene.sensor.automatic = false;
    std::string table;
    uint32_t material = 0, stride = 0;
    for (int i = 3; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--material") {
            material = 1;
        } else if (arg == "--visibility") {
            material = 2;
        } else if (arg == "--support") {
            material = 3;
        } else if (arg == "--terrain") {
            // Read the bearing surface before geometry at a root or a
            // neighbour writes a nearer sample into the depth attachment.
            scene.surfaceMask = true;
        } else if (arg == "--stride" && i + 1 < argc) {
            double q = number(argv[++i]);
            if (q < 1 || q > 64 || q != std::floor(q)) {
                throw std::invalid_argument("Invalid sampling stride");
            }
            stride = uint32_t(q);
        } else if (arg == "--look" && i + 13 < argc) {
            // Same spatial and projection arguments as build/look.
            auto at = [&](int k) { return number(argv[i + k]); };
            auto size = [&](int k) {
                double d = at(k);
                if (d < 16 || d > 8192 || d != std::floor(d)) {
                    throw std::invalid_argument("Invalid probe dimension");
                }
                return unsigned(d);
            };
            scene.camera = {
                {at(1), at(2), at(3)}, orientation(rad(at(4)), rad(at(5)), rad(at(6))), rad(at(9))};
            scene.light = {orientation(rad(at(7)), rad(at(8))).forward, at(12)};
            scene.density = at(11);
            view.extent = {size(10), size(13)};
            i += 13;
        } else if (arg == "--cover" && i + 1 < argc) {
            scene.weather.cover = number(argv[++i]);
        } else if (arg == "--shift" && i + 1 < argc) {
            scene.weather.offset += scene.weather.wind * number(argv[++i]);
        } else if (arg == "--series" && i + 1 < argc) {
            table = argv[++i];
        } else if (arg == "--cockpit" && i + 3 < argc) {
            seat(scene, number(argv[i + 1]), number(argv[i + 2]), number(argv[i + 3]));
            i += 3;
        } else if (arg == "--sun" && i + 2 < argc) {
            double az = number(argv[++i]);
            double el = number(argv[++i]);
            scene.light.sun = orientation(rad(az), rad(el)).forward;
        } else {
            throw std::runtime_error("Invalid option");
        }
    }

    auto size = view.extent;
    Terrain field;
    field.load({&view.map, 1}, 1);
    if (scene.aircraft.visible) {
        scene.aircraft.clearance = scene.aircraft.centre.z - field.ground(scene.aircraft.centre);
    }
    Gpu gpu;
    gpu.open();
    Probe probe;
    probe.create(gpu, field, size);
    probe.step = stride ? stride : table.empty() ? 1 : 4;
    if (probe.step > std::min(size.width, size.height)) {
        throw std::invalid_argument("Empty sampling grid");
    }
    probe.material = material;
    probe.attach(gpu, size);
    if (!table.empty()) {
        series(gpu, probe, field, view, table, base);
        return 0;
    }
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto source = probe.sky.frame(scene.camera, double(size.width) / size.height, scene.light);
    std::printf("width %u height %u stride %u\n", size.width, size.height, probe.step);
    report("sun", source.sun);
    report("direct", source.direct);
    report("ambient", source.ambient);
    report("cloud", scene.weather.phase(scene.camera.eye, scene.time));

    LightMeter meter;
    Sensor automatic;
    automatic.automatic = true;
    meter.advance(source, automatic, nullptr, -1.);
    auto cmd = gpu.begin();
    probe.record(cmd, 0, field, scene);
    probe.replayFrame(cmd, float(meter.reference), field, scene);
    probe.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng((base + ".png").c_str(), size, copy);
    std::ofstream out(base + ".f32", std::ios::binary);
    out.write(static_cast<const char *>(probe.report.ptr), std::streamsize(probe.report.size));
    out.close();
    if (!out) {
        throw std::runtime_error("Failed to save colour diagnostics");
    }
    // A held frame lets us evaluate the endpoint of the automatic controller
    // without advancing the cloud phase, lens jitter, sun, waves or pose.
    auto steady = endpoint(probe, meter, source);
    std::printf("gain %.10g steady %.10g\n", probe.optics.exposure.gain, steady.gain);
    std::printf("compression %.10g\n", steady.compression);
    if (scene.aircraft.visible) {
        // Keep rotor blur fixed when varying the gain and tone mapping.
        scene.sensor.shutter = probe.optics.exposure.shutter;
        std::printf("held-shutter %.10g\n", scene.sensor.shutter);
    }
    scene.light.exposure = steady.gain;
    cmd = gpu.begin();
    probe.record(cmd, 1, field, scene);
    probe.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng((base + "-steady.png").c_str(), size, copy);
    if (steady.compression > 0) {
        scene.sensor.compression = steady.compression;
        cmd = gpu.begin();
        probe.record(cmd, 0, field, scene);
        probe.final.readback(cmd, copy);
        gpu.finish(cmd);
        savePng((base + "-adaptive.png").c_str(), size, copy);
    }
    std::printf("Terrain adapted from © Kartverket under CC BY 4.0\n");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
