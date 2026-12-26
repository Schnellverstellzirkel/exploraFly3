#include "views.hpp"
#include "png.hpp"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <numeric>
#include <random>
#include <vector>

using namespace fly;

namespace {
// Overlay just the shader binary. Original descriptors and pipeline layout
// remain in use. Both pipelines outlive the last submitted command buffer.
struct Variant {
    Pass &owner;
    VkPipeline other{};
    bool on = true;

    Variant(Pass &pass, std::string name) : owner(pass) {
        auto path = std::filesystem::canonical("/proc/self/exe").parent_path() / "shaders" /
                    ("plots-base-" + name + ".comp.spv");
        std::ifstream input(path, std::ios::binary | std::ios::ate);
        auto n = input.tellg();
        if (n < 20 || n % 4) {
            throw std::runtime_error("Missing or incomplete control shader " + path.string());
        }
        std::vector<uint32_t> code(n / 4);
        if (!input.seekg(0).read(reinterpret_cast<char *>(code.data()), n)) {
            throw std::runtime_error("Short shader");
        }
        VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        module.codeSize = n;
        module.pCode = code.data();
        VkShaderModule handle{};
        VK_TRY(vkCreateShaderModule(owner.device, &module, nullptr, &handle));
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        pc.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pc.stage.module = handle;
        pc.stage.pName = "main";
        pc.layout = owner.layout;
        auto created =
            vkCreateComputePipelines(owner.device, VK_NULL_HANDLE, 1, &pc, nullptr, &other);
        vkDestroyShaderModule(owner.device, handle, nullptr);
        VK_TRY(created);
    }

    void select(bool enabled) {
        if (enabled != on) {
            std::swap(owner.pipeline, other);
            on = enabled;
        }
    }

    Variant(const Variant &) = delete;

    ~Variant() { vkDestroyPipeline(owner.device, other, nullptr); }
};

double elapsed(const Times &r, std::string_view stage) {
    if (stage == "total") {
        return r.total * 1000.;
    }
    for (unsigned i = 0; i < r.count; i++) {
        if (stage == r.names[i]) {
            return r.ms[i] * 1000.;
        }
    }
    throw std::runtime_error("Missing GPU stage");
}

double percentile(std::vector<double> &values, int rank) {
    auto at = values.begin() + values.size() * rank / 100;
    std::nth_element(values.begin(), at, values.end());
    return *at;
}

void summary(std::string_view stage, const std::vector<Times> &rows, int skip) {
    std::vector<double> without, with, diffs;
    for (int p = skip; p < int(rows.size() / 2); ++p) {
        double base = elapsed(rows[2 * p + (p & 1)], stage);
        double test = elapsed(rows[2 * p + 1 - (p & 1)], stage);
        with.push_back(test);
        without.push_back(base);
        diffs.push_back(test - base);
    }
    std::mt19937 gen(3493);
    // Keep every sample, including preemption. Report the difference
    // of lower deciles separately from quantiles of paired differences.
    // Both intervals resample complete pairs with replacement.
    auto a = without, b = with, d = diffs;
    std::vector<double> bootstrap(1000), decile(1000);
    for (size_t j = 0; j < bootstrap.size(); j++) {
        for (size_t i = 0; i < d.size(); i++) {
            size_t k = gen() % diffs.size();
            a[i] = without[k];
            b[i] = with[k];
            d[i] = diffs[k];
        }
        bootstrap[j] = percentile(d, 50);
        decile[j] = percentile(b, 10) - percentile(a, 10);
    }
    std::sort(bootstrap.begin(), bootstrap.end());
    std::sort(decile.begin(), decile.end());
    std::sort(diffs.begin(), diffs.end());
    double base10 = percentile(without, 10), test10 = percentile(with, 10);
    printf("%8s %8.2f %8.2f %7.2f %7.2f %7.2f %7.2f %7.2f %8.2f %8.2f %7.2f %7.2f %7.2f\n",
           stage.data(), percentile(without, 50), percentile(with, 50), diffs[diffs.size() / 2],
           bootstrap[25], bootstrap[974], diffs[diffs.size() * 95 / 100],
           diffs[diffs.size() * 99 / 100], base10, test10, test10 - base10, decile[25],
           decile[974]);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 3) {
        throw std::runtime_error(
            "usage: plots-bench olden|low|vatn PAIRS or plots-bench baseline FILE.png");
    }
    std::string mode = argv[1];
    bool still = mode == "baseline";
    if (!still && mode != "olden" && mode != "low" && mode != "vatn") {
        throw std::runtime_error("Unknown benchmark");
    }
    int pairs = still ? 0 : std::stoi(argv[2]);
    if (!still && (pairs < 10 || pairs > 1000)) {
        throw std::runtime_error("Use 10..1000 pairs");
    }
    auto view = reference(mode == "vatn" ? "vatn" : "olden");
    auto &scene = view.scene;
    VkExtent2D extent = still ? view.extent : VkExtent2D{1920, 1080};
    Terrain field;
    field.load({&view.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, extent);
    Variant land(renderer.shade, "land"), reflection(renderer.reflection, "mirror"),
        probe(renderer.surround, "panorama");
    auto select = [&](bool enabled) {
        land.select(enabled);
        reflection.select(enabled);
        probe.select(enabled);
    };
    if (still) {
        Buffer copy;
        copy.create(gpu, 4ull * extent.width * extent.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                    true);
        select(false);
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        renderer.final.readback(cmd, copy);
        gpu.finish(cmd);
        savePng(argv[2], extent, copy);
        return 0;
    }
    scene.temporal = false;
    scene.density = 168;
    if (mode == "low") {
        scene.camera = {{5560., 4080., 105.}, orientation(rad(197), rad(-33), rad(-7)), rad(59)};
    }
    auto camera = scene.camera;
    Frames queue;
    queue.create(gpu);
    constexpr int skip = 22;
    std::vector<Times> rows(2 * (pairs + skip));
    for (unsigned i = 0; i < rows.size(); ++i) {
        auto &frame = queue.slots[i % framesInFlight];
        frame.wait();
        if (i >= framesInFlight) {
            rows[i - framesInFlight] = frame.report;
        }
        const double t = double(std::max(0, int(i / 2) - skip)) / pairs;
        scene.camera = camera;
        scene.time = t;
        scene.camera.eye += camera.axes.forward * ((mode == "low" ? 45. : 120.) * t);
        if (scene.camera.eye.z < field.elevation(scene.camera.eye.x, scene.camera.eye.y) + 8.) {
            throw std::runtime_error("Benchmark track too low");
        }
        select(((i ^ (i / 2)) & 1) != 0);
        auto cmd = frame.begin();
        renderer.record(cmd, frame.index, field, scene, &frame);
        frame.submit();
    }
    queue.drain();
    for (unsigned i = rows.size() - framesInFlight; i < rows.size(); ++i) {
        rows[i] = queue.slots[i % framesInFlight].report;
    }
    printf("%s %ux%u %d AB/BA pairs, %d warmup pairs, microseconds\n", mode.c_str(), extent.width,
           extent.height, pairs, skip);
    printf("   stage base-p50 with-p50   d-p50   CI-lo   CI-hi   d-p95   d-p99 "
           "base-p10 with-p10   shift   CI-lo   CI-hi\n");
    for (auto stage : {"land", "mirror", "total"}) {
        summary(stage, rows, skip);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
