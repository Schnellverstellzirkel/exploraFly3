#include "views.hpp"
#include "scene.hpp"
#include "png.hpp"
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
    Buffer report, histogram;
    Pass replay, metering;

    void attach(const Gpu &gpu, VkExtent2D size) {
        size_t bytes = sizeof(Sample) * size.width * size.height;
        if (bytes > 128ull << 20) {
            throw std::runtime_error("Use the original reference dimensions");
        }
        report.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        histogram.create(gpu, sizeof(LightMeter::Histogram), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                         true);
        metering.compute(gpu, "optics_meter.comp", {texture(hdr, gpu.linear), storage(histogram)},
                         4);
        auto scene = uniform(uniforms, sceneStride);
#include "color-bindings.inc"
    }

    void replayFrame(VkCommandBuffer cmd, float reference) {
        // Re-evaluate the exact terrain and water inputs of frame zero.
        // Closer geometry can update depth after the terrain pass. The
        // difference against original HDR is retained to flag those pixels.
        depth.transition(cmd, sampled);
        replay.bind(cmd, 0);
        vkCmdDispatch(cmd, (hdr.extent.width + 7) / 8, (hdr.extent.height + 7) / 8, 1);
        metering.bind(cmd, 0, &reference);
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
} // namespace

int main(int argc, char **argv) try {
    using namespace fly;
    if (argc < 3) {
        throw std::runtime_error("color-probe VIEW OUTBASE [--cover fraction] [--shift seconds] "
                                 "[--sun azimuth elevation]");
    }
    auto view = reference(argv[1]);
    std::string base = argv[2];
    auto &scene = view.scene;
    scene.temporal = false;
    scene.sensor.automatic = false;
    for (int i = 3; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--cover" && i + 1 < argc) {
            scene.weather.cover = number(argv[++i]);
        } else if (arg == "--shift" && i + 1 < argc) {
            scene.weather.offset += scene.weather.wind * number(argv[++i]);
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
    Gpu gpu;
    gpu.open();
    Probe probe;
    probe.create(gpu, field, size);
    probe.attach(gpu, size);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto source = probe.sky.frame(scene.camera, double(size.width) / size.height, scene.light);
    std::printf("width %u height %u\n", size.width, size.height);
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
    probe.replayFrame(cmd, float(meter.reference));
    probe.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng((base + ".png").c_str(), size, copy);
    std::ofstream out(base + ".f32", std::ios::binary);
    out.write(static_cast<const char *>(probe.report.ptr), std::streamsize(probe.report.size));
    out.close();
    if (!out) {
        throw std::runtime_error("Failed to save colour diagnostics");
    }
    auto bins = static_cast<const LightMeter::Histogram *>(probe.histogram.ptr);
    if (std::accumulate(bins->begin(), bins->end(), 0u) != 2048u * 1024u) {
        throw std::runtime_error("Unexpected meter histogram mass");
    }
    // A held frame lets us evaluate the endpoint of the automatic controller
    // without advancing the cloud phase, lens jitter, sun, waves or pose.
    auto endpoint = meter.advance(source, automatic, bins, -1.);
    std::printf("gain %.10g steady %.10g\n", probe.optics.exposure.gain, endpoint.gain);
    scene.light.exposure = endpoint.gain;
    cmd = gpu.begin();
    probe.record(cmd, 1, field, scene);
    probe.final.readback(cmd, copy);
    gpu.finish(cmd);
    savePng((base + "-steady.png").c_str(), size, copy);
    std::printf("Terrain adapted from © Kartverket under CC BY 4.0\n");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 2;
}
