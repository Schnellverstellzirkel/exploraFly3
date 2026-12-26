// Alternate two land pipelines against the same G-buffer. Use the live
// descriptor set, push state, and lighting. Rebuilding the whole scene for
// each path introduces unrelated startup, scheduling and thermal variance.
#include "renderer.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <vector>
using namespace fly;

namespace {
struct Pipeline {
    VkDevice device{};
    VkPipeline handle{};
    VkShaderModule module{};

    ~Pipeline() {
        vkDestroyPipeline(device, handle, nullptr);
        vkDestroyShaderModule(device, module, nullptr);
    }

    void create(const Gpu &gpu, const Pass &pass, const char *path) {
        device = gpu.device;
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        auto n = in.tellg();
        if (n < 20 || n % 4) {
            throw std::runtime_error("Invalid land module size");
        }
        std::vector<uint32_t> code(size_t(n) / 4);
        in.seekg(0);
        if (!in.read(reinterpret_cast<char *>(code.data()), n)) {
            throw std::runtime_error("Missing land module");
        }
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.pCode = code.data();
        sm.codeSize = n;
        VK_TRY(vkCreateShaderModule(device, &sm, nullptr, &module));
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
                    nullptr,
                    0,
                    VK_SHADER_STAGE_COMPUTE_BIT,
                    module,
                    "main"};
        pc.layout = pass.layout;
        VK_TRY(vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pc, nullptr, &handle));
    }
};

struct Pose {
    Point eye;
    double heading, pitch, sunHeading, sunPitch;
};

constexpr Pose poses[]{{{-4400, 9230, 59}, 113, -3, 175, 19},
                       {{-2400, 8350, 432}, 121, -22, 135, 13},
                       {{-3600, 8900, 1400}, 86, -38, 22, 5}};

void summarize(const char *label, std::vector<double> &samples) {
    std::sort(samples.begin(), samples.end());
    auto q = [&](double fraction) { return samples[size_t((samples.size() - 1) * fraction)]; };
    double sum = 0.;
    for (auto time : samples) {
        sum += time;
    }
    printf("%s %zu land dispatches ms mean %.6f p10 %.6f p50 %.6f p95 %.6f p99 %.6f max %.6f\n",
           label, samples.size(), sum / samples.size(), q(.10), q(.5), q(.95), q(.99),
           samples.back());
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 4) {
        throw std::runtime_error("pairs <original land.spv> <variant land.spv> <batches>");
    }
    int batches = std::stoi(argv[3]);
    if (batches < 0 || batches > 100) {
        throw std::runtime_error("Expected 0 to 100 batches");
    }
    Gpu gpu;
    gpu.open();
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &driver};
    vkGetPhysicalDeviceProperties2(gpu.physical, &info);
    printf("%s · %s · raw version %08x\n", driver.driverName, driver.driverInfo,
           info.properties.driverVersion);
    Terrain field;
    field.loadFjord();
    Renderer r;
    VkExtent2D dims = batches ? VkExtent2D{1920, 1080} : VkExtent2D{640, 360};
    r.create(gpu, field, dims);
    Pipeline methods[2];
    Buffer pixels[2];
    for (int i = 0; i < 2; i++) {
        methods[i].create(gpu, r.shade, argv[i + 1]);
        pixels[i].create(gpu, 4ull * dims.width * dims.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                         true);
    }
    Frame timer;
    timer.create(gpu, 0);
    if (!timer.queries) {
        throw std::runtime_error("GPU timestamps unavailable");
    }
    for (auto pose : poses) {
        printf("Eye %.0f %.0f %.0f\n", pose.eye.x, pose.eye.y, pose.eye.z);
        Scene scene;
        scene.camera.eye = pose.eye;
        scene.camera.axes = orientation(rad(pose.heading), rad(pose.pitch));
        scene.light.sun = orientation(rad(pose.sunHeading), rad(pose.sunPitch)).forward;
        scene.temporal = false;
        auto initial = gpu.begin();
        r.record(initial, 0, field, scene);
        r.depth.transition(initial, sampled);
        gpu.finish(initial);
        const float meshLimits[]{float(scene.density),
                                 float(r.relief.tiles.clearance2(field, scene.camera.eye))};
        if (r.shade.pushSize && r.shade.pushSize != sizeof(meshLimits)) {
            throw std::runtime_error("Land push constants differ from mesh limits");
        }
        auto evaluate = [&](VkCommandBuffer cmd, int method) {
            r.hdr.transition(cmd, storeOnly);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, methods[method].handle);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, r.shade.layout, 0, 1,
                                    &r.shade.sets[0], 0, nullptr);
            if (r.shade.pushSize) {
                vkCmdPushConstants(cmd, r.shade.layout, r.shade.stages, 0, r.shade.pushSize,
                                   meshLimits);
            }
            vkCmdDispatch(cmd, dims.width / 8, dims.height / 8, 1);
        };
        for (int i = 0; i < 2; i++) {
            auto cmd = gpu.begin();
            evaluate(cmd, i);
            r.hdr.transition(cmd, sampled);
            r.final.transition(cmd, storeOnly);
            r.display.bind(cmd, 0);
            vkCmdDispatch(cmd, dims.width / 8, dims.height / 8, 1);
            r.final.readback(cmd, pixels[i]);
            gpu.finish(cmd);
        }
        size_t different = 0;
        auto a = static_cast<const uint8_t *>(pixels[0].ptr);
        auto b = static_cast<const uint8_t *>(pixels[1].ptr);
        for (size_t i = 0; i < pixels[0].size; i++) {
            different += a[i] != b[i];
        }
        printf("Different display bytes %zu / %zu\n", different, size_t(pixels[0].size));
        if (different) {
            throw std::runtime_error("Visibility reorder changed output");
        }
        if (!batches) {
            continue;
        }
        std::array<std::vector<double>, 2> samples;
        for (auto &v : samples) {
            v.reserve(batches * 4);
        }
        for (int j = -4; j < batches; j++) {
            auto cmd = timer.begin();
            constexpr int pattern[]{0, 1, 1, 0, 1, 0, 0, 1};
            for (auto i : pattern) {
                evaluate(cmd, i ^ (j & 1));
                timer.mark("land");
            }
            timer.submit();
            timer.wait();
            if (j < 0) {
                continue;
            }
            for (size_t i = 0; i < std::size(pattern); i++) {
                samples[pattern[i] ^ (j & 1)].push_back(timer.report.ms[i]);
            }
        }
        summarize("before", samples[0]);
        summarize("after", samples[1]);
    }
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
