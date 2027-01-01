#include "views.hpp"
#include "buffer_dependency.hpp"
#include "png.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
using namespace fly;

namespace {
using Clock = std::chrono::steady_clock;

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct Run {
    const char *name;
    double x, y, agl, yaw, tilt;
    double fov = 47.392755, standoff = 0.;
};

constexpr Run cases[]{{"old", 0, 0, 0, 0, 0},
                      {"valley", 5384., 2890., 12., 272., -6.},
                      {"strip", 3991., 1402., 4., 344., -6.},
                      {"stand", 5384., 2890., 10., 98., -12.},
                      {"treetop", 5384., 2890., 31., 98., -45.},
                      {"slope", 5384., 2890., 133., 98., -47.},
                      {"farm", 5030., 4140., 25., 160., -18.}};
// A second orbit about the same survey stems. Fixed metres above the
// ellipsoid avoid a moving camera when the ground tessellator changes.
// Distances here include the radius of the crown.
constexpr Run shoots[]{
    {"leader", 5401.844, 2892.469, 194.3, 83., -18., 47.39, 3.65},
    {"spruce", 5401.844, 2892.469, 194.3, 83., -18., 47.39, 8.5},
    {"needle", 5401.844, 2892.469, 194.3, 83., -18., 12., 5.1},
    {"whorl", 5401.844, 2892.469, 194.3, 83., -18., 47.39, 27.},
    {"stand90", 5401.844, 2892.469, 194.3, 83., -18., 47.39, 90.},
    {"downy", 5397.719, 2890.031, 184.3, 274., 2., 47.39, 3.7},
    {"birch", 5397.719, 2890.031, 184.3, 110., -4., 47.39, 6.5},
    {"pine", 5395.906, 2888.156, 186.7, 42., -16., 47.39, 6.4},
    {"foot", 5397.719, 2890.031, 179.1, 150., -18., 47.39, 4.5},
    {"roots", 3979.094, 1423.844, 3.54, 262., -9., 47.39, 3.5},
    {"brush", 3979.094, 1423.844, 4.2, 288., 3., 47.39, 10.},
    {"glade", 3979.094, 1423.844, 8.75, 294., 7., 47.39, 15.},
    // Keep the historical cameras above fixed when surveying changes to
    // stand composition. These target the classes assigned using SR16.
    {"mappedSpruce", 5395.906, 2888.156, 187.3, 42., -16., 47.39, 5.8},
    {"mappedNeedle", 5395.906, 2888.156, 187.3, 42., -16., 12., 3.4},
    {"mappedPine", 5422.844, 2874.281, 253., 83., -15., 47.39, 6.4},
    {"mappedFork", 5401.844, 2892.469, 194.3, 83., -18., 47.39, 8.5},
};

// The same foot from several sides and through the projected transition.
constexpr Run collars[]{
    {"face", 3979.094, 1423.844, 3.2, 262., -9., 47.39, 2.5},
    {"profile", 3979.094, 1423.844, 3.2, 352., -20., 47.39, 2.5},
    {"heel", 3979.094, 1423.844, 3.2, 82., -9., 47.39, 2.5},
    {"edge", 3979.094, 1423.844, 3.2, 172., -18., 47.39, 2.5},
    {"plan", 3979.094, 1423.844, 3.2, 262., -68., 47.39, 2.75},
    {"bark", 3979.094, 1423.844, 3.65, 262., -11., 27., 1.5},
    {"tree20", 3979.094, 1423.844, 3.2, 262., -7., 47.39, 20.},
    {"tree30", 3979.094, 1423.844, 3.2, 262., -7., 47.39, 30.},
    {"tree40", 3979.094, 1423.844, 3.2, 262., -7., 47.39, 40.},
};

// Observe the same crook in the western wall from a sequence of distances,
// then vary only the focal length at 2 km. Horizontal coordinates are
// relative to the Olden survey centre. Keep the timing suite independent.
constexpr Run reliefCases[]{
    {"wall50", 3067.5, 3687.5, 0., -16.75, -14., 47.392755, 50.},
    {"wall100", 3067.5, 3687.5, 0., -16.75, -14., 47.392755, 100.},
    {"wall500", 3067.5, 3687.5, 0., -16.75, -14., 47.392755, 500.},
    {"wall2000", 3067.5, 3687.5, 0., -16.75, -14., 47.392755, 2000.},
    {"wall10deg", 3067.5, 3687.5, 0., -16.75, -14., 10., 2000.},
    {"wall2deg", 3067.5, 3687.5, 0., -16.75, -14., 2., 2000.},
    {"buttress", 6155., 392.5, 0., 46.64, -10., 32., 840.},
    {"ice", 4587.5, -7687.5, 0., 161.3, -9., 33., 1480.},
};
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2) {
        throw std::runtime_error("inspection OUTPUT_PREFIX [count width case]");
    }
    int frames = argc > 2 ? std::atoi(argv[2]) : 8;
    uint32_t width = argc > 3 ? unsigned(std::atoi(argv[3])) : 1280u;
    std::string_view only = argc > 4 ? argv[4] : "";
    if (width < 64 || width > 4096 || frames < 1 || frames > 10000) {
        throw std::runtime_error("Bad run length or width");
    }
    auto start = Clock::now();
    auto ref = reference("olden");
    VkExtent2D size{width, width * 786 / 1280};
    Terrain field;
    field.load({&ref.map, 1}, 1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu, field, size);
    Frames queue;
    queue.create(gpu);
    printf("setup %.1f ms\n", elapsed(start));
    Buffer counts;
    counts.create(gpu, sizeof(Sprigs::Record), VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Buffer copy;
    copy.create(gpu, 4ull * size.width * size.height, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    bool relief = only == "relief" || std::any_of(std::begin(reliefCases), std::end(reliefCases),
                                                  [&](auto &c) { return only == c.name; });
    bool collar = only == "collars" || std::any_of(std::begin(collars), std::end(collars),
                                                   [&](auto &c) { return only == c.name; });
    bool foliage =
        collar || only == "shoots" ||
        std::any_of(std::begin(shoots), std::end(shoots), [&](auto &c) { return only == c.name; });
    for (auto camera : collar    ? std::span<const Run>(collars)
                       : foliage ? std::span<const Run>(shoots)
                       : relief  ? std::span<const Run>(reliefCases)
                                 : std::span<const Run>(cases)) {
        if (!only.empty() && only != "shoots" && only != "collars" && only != "relief" &&
            only != camera.name) {
            continue;
        }
        Scene scene = ref.scene;
        if (camera.agl > 0. || camera.standoff > 0.) {
            double h = foliage ? 0. : field.elevation(camera.x, camera.y);
            scene.camera = {{camera.x, camera.y, camera.agl + h},
                            orientation(rad(camera.yaw), rad(camera.tilt)),
                            rad(camera.fov)};
            scene.camera.eye = scene.camera.eye - scene.camera.axes.forward * camera.standoff;
            scene.density = 168.;
        }
        if (foliage) {
            // Use the live meter and the same completed-reading prime as offline
            // captures. Manual exposure pins the camera to infinity.
            scene.sensor.automatic = true;
            renderer.optics.prime();
        }
        auto eye = scene.camera.eye;
        int patches = 0;
        std::vector<double> cpu, forest, gputotal, terrain;
        for (int i = 0; i < frames + 4; ++i) {
            auto &slot = queue.slots[i % framesInFlight];
            slot.wait();
            if (i >= 4) {
                gputotal.push_back(slot.report.total);
                double time = 0, depth = 0;
                for (unsigned j = 0; j < slot.report.count; ++j) {
                    if (std::string_view(slot.report.names[j]) == "depth") {
                        depth += slot.report.ms[j];
                    }
                    if (std::string_view(slot.report.names[j]) == "forest") {
                        time += slot.report.ms[j];
                    }
                }
                forest.push_back(time);
                terrain.push_back(depth);
            }
            auto before = Clock::now();
            scene.time = i / 120.;
            auto cmd = slot.begin();
            patches = renderer.record(cmd, slot.index, field, scene, &slot);
            if (i >= 4) {
                cpu.push_back(elapsed(before));
            }
            if (i == frames + 3) {
                renderer.final.readback(cmd, copy);
                if (renderer.forest.stats.selected) {
                    auto &s = renderer.forest.sprigs.stream;
                    constexpr auto copyStage = VK_PIPELINE_STAGE_2_COPY_BIT;
                    bufferDependency(cmd, s, 0, counts.size,
                                     VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | updateStages,
                                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT |
                                         VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                     copyStage, VK_ACCESS_2_TRANSFER_READ_BIT);
                    VkBufferCopy region{0, 0, counts.size};
                    vkCmdCopyBuffer(cmd, s.handle, counts.handle, 1, &region);
                    bufferDependency(cmd, s, 0, counts.size, copyStage, 0, updateStages,
                                     VK_ACCESS_2_TRANSFER_WRITE_BIT);
                    bufferDependency(cmd, counts, 0, counts.size, copyStage,
                                     VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                                     VK_ACCESS_2_HOST_READ_BIT);
                }
            }
            slot.submit();
        }
        queue.drain();
        if (std::string_view(argv[1]) != "-") {
            auto path = std::string(argv[1]) + "-" + camera.name + ".png";
            savePng(path.c_str(), size, copy);
        }
        auto s = renderer.forest.stats;
        printf("%s (%.2f %.2f %.2f) forest %u pages, %u candidates, %u meshes, %u draws",
               camera.name, eye.x, eye.y, eye.z, s.pages, s.candidates, s.meshes, s.draws);
        if (s.selected) {
            auto &record = *static_cast<const Sprigs::Record *>(counts.ptr);
            unsigned plants = 0, cost = 0, demand = 0, triangles = 0;
            constexpr unsigned block = 3 * Sprigs::block;
            for (auto &c : record.commands) {
                plants += c.instanceCount;
                cost += c.instanceCount * ((c.indexCount + block - 1) / block);
                triangles += c.instanceCount * c.indexCount / 3;
            }
            for (auto n : record.histogram) {
                demand += n;
            }
            // The GPU divides one block into 32 units across adjacent bins.
            if (demand % 32) {
                throw std::runtime_error("Partial shoot charge");
            }
            demand /= 32;
            printf(" | shoots: %u trees %u sprigs %u tri %u/%u", s.selected, plants, triangles,
                   cost, demand);
            if (cost > Sprigs::limit || cost > demand || triangles > 524288) {
                throw std::runtime_error("Terminal assembly budget exceeded");
            }
        }
        auto show = [&](std::vector<double> &x, const char *name) {
            std::sort(x.begin(), x.end());
            printf(" | %s %.4f/%.4f", name, x[frames / 2], x[frames * 95 / 100]);
        };
        show(cpu, "record");
        show(forest, "forest");
        show(gputotal, "GPU");
        printf(" | %d patches", patches);
        show(terrain, "depth");
        printf(" ms p50/p95 | focus %.5f/m coc %.2f gain %.5f\n", renderer.optics.focusDiopter(),
               renderer.optics.cocScale(), renderer.optics.exposure.gain);
        fflush(stdout);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
