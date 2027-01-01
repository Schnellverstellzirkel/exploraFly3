#include "views.hpp"
#include "shoreflora.hpp"
#include "png.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace fly {
bool labEnabled = false;
double labCPU = 0.;
} // namespace fly

using namespace fly;
using Clock = std::chrono::steady_clock;

namespace {
void snapshot(const Gpu &gpu, const ShoreFlora &shore, uint32_t frame, const char *path) {
    auto groups = shore.counts[frame];
    if (!groups) {
        puts("No groups");
        return;
    }
    Buffer dst;
    dst.create(gpu, shore::streamStride, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_CLEAR_BIT |
                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    VkBufferCopy region{shore::streamStride * frame, 0, shore::streamStride};
    vkCmdCopyBuffer(cmd, shore.stream.handle, dst.handle, 1, &region);
    b.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
    b.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
    vkCmdPipelineBarrier2(cmd, &d);
    gpu.finish(cmd);
    auto words = static_cast<uint32_t *>(dst.ptr);
    if (words[6] > shore::maxInstances || words[1] + words[10] != words[6]) {
        throw std::runtime_error("bad indirect");
    }
    constexpr auto offset=shore::firstInstanceByte/4;
    if(words[17]>4*shore::shootBatches)throw std::runtime_error("overfull shoots");
    if (path) {
        auto *file = std::fopen(path, "wb");
        if (!file) {
            throw std::runtime_error("Cannot open instance capture");
        }
        // Keep the socket capture independent of the transient shoot worklist.
        size_t items = words[1] + words[10];
        size_t start = (shore::streamLength / 4) - 8 * words[10];
        size_t written = std::fwrite(words, 1, 64, file);
        written += std::fwrite(words + offset, 1, 32 * words[1], file);
        written += std::fwrite(words + start, 1, 32 * words[10], file);
        if (std::fclose(file) || written != 64 + items * 32) {
            throw std::runtime_error("Incomplete instance capture");
        }
    }
    unsigned sizes[5]{};
    for (unsigned i = 0; i < words[1]; ++i) {
        float width;
        memcpy(&width, &words[offset + 3 + i * 8], 4);
        ++sizes[width < .2f ? 0 : width < .4f ? 1 : width < .8f ? 2 : width < 1.6f ? 3 : 4];
    }
    printf(
        "%u groups %u stones %u shrubs %u shoot lanes. Final widths <.2 %u, <.4 %u, <.8 %u, <1.6 %u, larger %u\n",
        groups, words[1], words[10],words[17], sizes[0], sizes[1], sizes[2], sizes[3], sizes[4]);
}

void save(const Gpu &gpu, Renderer &r, const char *prefix, const char *suffix) {
    auto size = r.final.extent;
    Buffer dst;
    dst.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto cmd = gpu.begin();
    r.final.readback(cmd, dst);
    gpu.finish(cmd);
    auto name = std::string(prefix) + suffix + ".png";
    savePng(name.c_str(), size, dst);
    printf("%s %ux%u terrain adapted from ©Kartverket CC BY 4.0\n", name.c_str(), size.width,
           size.height);
}

void summarize(const char *label, std::vector<double> v) {
    std::sort(v.begin(), v.end());
    auto q = [&](double p) { return v[size_t(p * (v.size() - 1))]; };
    printf("%-13s %9.3f %9.3f %9.3f %9.3f\n", label, q(.5), q(.95), q(.99), v.back());
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 3) {
        throw std::runtime_error(
            "shoreflora-lab vatn|olden|tafjord PREFIX [frames [w h [x y z heading "
            "pitch roll sunHeading sunPitch fov density [exposure]]]]");
    }
    auto v = reference(argv[1]);
    Terrain field;
    if (std::string_view(argv[1]) == "tafjord") {
        field.loadSurvey(v.map);
    } else {
        field.load({&v.map, 1}, 1);
    }
    auto &scene = v.scene;
    auto &camera = scene.camera;
    if (argc > 5) {
        v.extent = {uint32_t(atoi(argv[4])), uint32_t(atoi(argv[5]))};
    }
    if (argc >= 16) {
        camera.eye = {atof(argv[6]), atof(argv[7]), atof(argv[8])};
        camera.axes = orientation(rad(atof(argv[9])), rad(atof(argv[10])), rad(atof(argv[11])));
        scene.light.sun = orientation(rad(atof(argv[12])), rad(atof(argv[13]))).forward;
        camera.verticalFov = rad(atof(argv[14]));
        scene.density = atof(argv[15]);
        scene.weather.cover = 0.;
        if (argc > 16) {
            scene.light.exposure = atof(argv[16]);
        }
    }
    const std::string_view sensor =
        std::getenv("SHORE_VIEW") ? std::getenv("SHORE_VIEW") : "camera";
    if (sensor != "eye" && sensor != "glasses" && sensor != "camera") {
        throw std::invalid_argument("SHORE_VIEW must be eye, glasses or camera");
    }
    scene.sensor.lockedEye = sensor == "eye";
    scene.sensor.glasses = sensor == "glasses";
    int n = argc > 3 ? atoi(argv[3]) : 0;
    int warmup = n ? 24 : 0;
    if (auto *value = std::getenv("SHORE_WARMUP"); n && value) {
        warmup = std::clamp(atoi(value), 0, 120);
    }
    bool paired = std::getenv("SHORE_PAIR") != nullptr;
    const char *series = std::getenv("SHORE_SERIES");
    const bool every = series && std::string_view(series) == "all";
    const char *samplePath = std::getenv("SHORE_SAMPLES");
    const char *sweep = std::getenv("SHORE_TRAVEL");
    const bool motion = sweep || std::getenv("SHORE_MOTION");
    const double travel = sweep ? std::stod(sweep) : motion ? 16. : 0.;
    if (!std::isfinite(travel)) {
        throw std::invalid_argument("SHORE_TRAVEL requires a finite lateral distance in metres");
    }
    if (n < 0 || n > 1000 || v.extent.width < 32 || v.extent.height < 16 || v.extent.width > 4096 ||
        v.extent.height > 4096) {
        throw std::runtime_error("out of range");
    }
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    const auto &shore = renderer.shore;
    renderer.create(gpu, field, v.extent);
    printf("AGL %.3f m. Resident requested %lu bytes.\n", camera.eye.z - field.ground(camera.eye),
           shore.stream.size + shore.groups.size + shore.geometry.size + shore.twigs.size +
               shore.banks.size + shore.canopy.extent.width * shore.canopy.extent.height);
    auto chart = shore.chart;
    if (chart != renderer.contactLakes.shoreline) {
        throw std::runtime_error("renderer and contact use different banks");
    }
    if (chart) {
        printf("%zu bank pieces, %zu CPU bytes reserved\n", chart->blocks.size(),
               sizeof(*chart) + sizeof(shore::Block) * chart->blocks.capacity() +
                   sizeof(shore::Bank) * chart->banks.capacity() +
                   sizeof(uint32_t) * chart->row.capacity());
    }
    Camera base = camera;
    for (int enabled : {0, 1}) {
        labEnabled = enabled || paired;
        renderer.shore.chart = enabled || !paired ? chart : nullptr;
        scene.temporal = std::getenv("SHORE_TAA") != nullptr;
        Frames queue;
        queue.create(gpu);
        std::vector<Times> readings(std::max(1, n));
        std::vector<double> prepare, work;
        for (int i = -warmup; i < std::max(1, n); ++i) {
            auto &frame = queue.slots[(i + warmup) % framesInFlight];
            frame.wait();
            if (i >= int(framesInFlight)) {
                readings[i - framesInFlight] = frame.report;
            }
            double t = motion && n > 0 ? double(std::max(i, 0)) / n : 0.;
            scene.time = t;
            camera = base;
            camera.eye += base.axes.right * ((t - .5) * travel);
            auto start = Clock::now();
            auto cmd = frame.begin();
            renderer.record(cmd, frame.index, field, scene, &frame);
            frame.submit();
            auto elapsed = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
            if (i >= 0) {
                prepare.push_back(labCPU);
                work.push_back(elapsed);
                if (series && enabled &&
                    (every || (n >= 4 && (i == 0 || i == n / 4 || i == n / 2 || i == 3 * n / 4 ||
                                          i == n - 1)))) {
                    queue.drain();
                    auto suffix = "-f" + std::to_string(i);
                    save(gpu, renderer, argv[2], suffix.c_str());
                    if (samplePath) {
                        auto path = std::string(samplePath) + suffix;
                        snapshot(gpu, shore, frame.index, path.c_str());
                    }
                }
            }
        }
        queue.drain();
        for (int i = std::max(0, int(readings.size()) - int(framesInFlight));
             i < int(readings.size()); ++i) {
            readings[i] = queue.slots[(i + warmup) % framesInFlight].report;
        }
        printf("%s=%d  microseconds   p50       p95       p99       max\n",
               paired ? "chart" : "shore", enabled);
        auto report = [&](const char *name, bool total) {
            std::vector<double> readingsUs;
            for (auto &t : readings) {
                if (total) {
                    readingsUs.push_back(1000. * t.total);
                } else {
                    for (unsigned j = 0; j < t.count; ++j) {
                        if (std::strcmp(t.names[j], name) == 0) {
                            readingsUs.push_back(1000. * t.ms[j]);
                        }
                    }
                }
            }
            summarize(name, readingsUs);
        };
        summarize("CPU record", work);
        if (labEnabled) {
            summarize("CPU prepare", prepare);
        }
        report("GPU total", true);
        for (unsigned j = 0; j < readings[0].count; ++j) {
            report(readings[0].names[j], false);
        }
        if (labEnabled) {
            snapshot(gpu, shore, (readings.size() - 1 + warmup) % framesInFlight, samplePath);
        }
        save(gpu, renderer, argv[2], enabled ? "" : "-before");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
