// End-to-end measurement for the static shoreline shader, using a private
// copy of the scene constants and an HDR target that allows test readback.
#include "scene.hpp"
#include "views.hpp"
#include "journey.hpp"
#include "villages_clearance.hpp"
#include "lanes.hpp"
#include "hydroedge_lab.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>

using namespace fly;

namespace {
struct Color {
    _Float16 rgb[3], depth;
};

static_assert(sizeof(Color) == 8);

struct Inputs {
    const Image &depth, &sky, &heights, &shadow, &climate, &stone, &scatter, &through, &mirror,
        &sea, &crest, &lake, &caster, &vegetation, &cloud, &layer, &coast, &region, &optics, &grass,
        &plots, &talus, &strata;
    const Buffer &lanes, &villageCover;
};

struct Comparison {
    VkExtent2D size{};
    Buffer scene, copy;
    Image hdr;
    Pass plain, area;
    std::array<float, 2> meshLimits{};

    void create(const Gpu &gpu, Inputs in) {
        size = in.depth.extent;
        scene.create(gpu, sceneStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        hdr.create(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT,
                   VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        copy.create(gpu, VkDeviceSize(size.width) * size.height * sizeof(Color),
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        auto bindings = {uniform(scene, sceneStride),
                         texture(in.depth, gpu.nearest),
                         texture(in.sky, gpu.linear),
                         texture(in.heights, gpu.linear),
                         output(hdr),
                         texture(in.shadow, gpu.repeat),
                         texture(in.climate, gpu.linear),
                         texture(in.stone, gpu.repeat),
                         texture(in.scatter, gpu.linear),
                         texture(in.through, gpu.linear),
                         texture(in.mirror, gpu.linear),
                         texture(in.sea, gpu.repeat),
                         texture(in.crest, gpu.nearest),
                         texture(in.lake, gpu.linear),
                         texture(in.caster, gpu.nearest),
                         slot(15, texture(in.talus, gpu.repeat)),
                         slot(16, texture(in.strata, gpu.repeat)),
                         slot(17, texture(in.vegetation, gpu.linear)),
                         slot(20, texture(in.cloud, gpu.repeat)),
                         slot(21, texture(in.layer, gpu.linear)),
                         slot(22, texture(in.coast, gpu.linear)),
                         slot(23, texture(in.region, gpu.linear)),
                         slot(24, texture(in.optics, gpu.linear)),
                         slot(25, texture(in.grass, gpu.repeat)),
                         slot(26, storage(in.lanes)),
                         slot(27, texture(in.plots, gpu.linear)),
                         slot(28, storage(in.villageCover))};
        plain.compute(gpu, "hydroedge_point.comp", bindings);
        area.compute(gpu, "land.comp", bindings, sizeof(meshLimits));
    }

    void dispatch(VkCommandBuffer cmd, bool filtered) {
        hdr.transition(cmd, storeOnly);
        (filtered ? area : plain).bind(cmd, 0, meshLimits.data());
        vkCmdDispatch(cmd, (size.width + 7) / 8, (size.height + 7) / 8, 1);
    }

    std::vector<Color> read(const Gpu &gpu, bool filtered) {
        auto cmd = gpu.begin();
        dispatch(cmd, filtered);
        hdr.readback(cmd, copy);
        gpu.finish(cmd);
        auto p = static_cast<const Color *>(copy.ptr);
        return {p, p + size.width * size.height};
    }

    void verify(const Gpu &gpu, Uniforms state) {
        for (int mask = 0; mask < 2; mask++) {
            state.options.y = float(mask);
            std::memcpy(scene.ptr, &state, sizeof(state));
            auto base = read(gpu, false), filtered = read(gpu, true);
            int changed = 0, depths = 0;
            double peak = 0;
            for (size_t i = 0; i < base.size(); i++) {
                Color a = base[i], b = filtered[i];
                depths += a.depth != b.depth;
                if (!std::isfinite(float(b.depth))) {
                    throw std::runtime_error("Invalid axial depth");
                }
                double d = 0;
                for (int k = 0; k < 3; k++) {
                    if (!std::isfinite(float(b.rgb[k])) || !std::isfinite(float(a.rgb[k]))) {
                        throw std::runtime_error("Invalid HDR output");
                    }
                    d = std::max(d, std::abs(double(a.rgb[k]) - double(b.rgb[k])));
                }
                peak = std::max(peak, d);
                changed += d > 0;
            }
            printf("%s · %d / %zu pixels changed · peak %.7g · depth changes %d\n",
                   mask ? "categories" : "HDR", changed, base.size(), peak, depths);
            if (depths || (mask && changed) || (!mask && !changed)) {
                throw std::runtime_error("Unexpected shading or classification difference");
            }
        }
        state.options.y = 0;
        std::memcpy(scene.ptr, &state, sizeof(state));
    }
};

void bindCost(const Gpu &gpu, const Comparison &pair) {
    using Clock = std::chrono::steady_clock;
    constexpr int repeats = 128;
    std::array<double, 256> base{}, test{}, delta{};
    Frame frame;
    frame.create(gpu, 0, false);
    for (int batch = -32; batch < int(base.size()); ++batch) {
        auto cmd = frame.begin();
        double sample[2]{};
        for (int j = 0; j < 2; j++) {
            int i = j ^ (batch & 1);
            auto &pass = i ? pair.area : pair.plain;
            auto begin = Clock::now();
            for (int k = 0; k < repeats; ++k) {
                pass.bind(cmd, k & 1, pair.meshLimits.data());
            }
            auto elapsed = Clock::now() - begin;
            sample[i] = std::chrono::duration<double, std::nano>(elapsed).count() / repeats;
        }
        // Discard the recording. Only host command encoding is being timed.
        VK_TRY(vkEndCommandBuffer(cmd));
        if (batch >= 0) {
            base[batch] = sample[0];
            test[batch] = sample[1];
            delta[batch] = sample[1] - sample[0];
        }
    }
    auto print = [](const char *name, auto &v) {
        std::sort(v.begin(), v.end());
        auto p = [&](double q) { return v[size_t(q * (v.size() - 1))]; };
        printf("%s %.3f %.3f %.3f\n", name, p(.5), p(.95), p(.99));
    };
    printf("%zu paired CPU recordings of %d binds · p50 / p95 / p99 ns per bind\n", base.size(),
           repeats);
    print("point", base);
    print("area ", test);
    print("delta", delta);
}

void fill(const Gpu &gpu, Image &img, uint32_t slices = 1, uint32_t layers = 1) {
    img.create(gpu, {8, 8}, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 1, slices, layers);
    auto cmd = gpu.begin();
    img.transition(cmd, copyTo);
    VkClearColorValue color{{.5f, .5f, .5f, .5f}};
    vkCmdClearColorImage(cmd, img.handle, copyTo.layout, &color, 1, &img.range);
    img.transition(cmd, sampled);
    gpu.finish(cmd);
}

void drawCrests(VkCommandBuffer cmd, Image &target, const Pass &crests, const Buffer &indices) {
    beginDrawing(cmd, nullptr, &target, true);
    crests.bind(cmd, 0);
    vkCmdBindIndexBuffer(cmd, indices.handle, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, patchCells * patchCells * 6, 32 * 12, 0, 0, 0);
    vkCmdEndRendering(cmd);
    target.transition(cmd, sampled);
}

void smokeCrests(const Gpu &gpu, Image &target, const Image &neutral, const Image &bands,
                 const Buffer &scene) {
    Pass crests;
    crests.graphics(gpu, "crests.vert", nullptr, {},
                    {uniform(scene, sceneStride), texture(bands, gpu.repeat),
                     slot(22, texture(neutral, gpu.linear)),
                     slot(24, texture(neutral, gpu.linear))});
    uint16_t order[patchCells * patchCells * 6];
    auto next = order;
    for (int j = 0; j < patchCells; j++) {
        for (int i = 0; i < patchCells; i++) {
            int a = j * (patchCells + 1) + i, b = a + 1, c = b + patchCells, d = c + 1;
            for (int index : {a, b, d, a, d, c}) {
                *next++ = uint16_t(index);
            }
        }
    }
    Buffer indices;
    indices.upload(gpu, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, order, sizeof(order));
    auto cmd = gpu.begin();
    drawCrests(cmd, target, crests, indices);
    gpu.finish(cmd);
}

template <class Draw>
void radiance(const Gpu &gpu, Camera origin, Comparison &pair, Uniforms scene, hydroedge::Crop crop,
              Draw draw);

void smoke(const Gpu &gpu, bool measureBinds) {
    constexpr int width = 79, height = 57, side = 64;
    constexpr VkExtent2D size{width, height};
    constexpr double aspect = double(width) / height;
    Image neutral, volume, array, heights;
    fill(gpu, neutral);
    fill(gpu, volume, 2);
    fill(gpu, array, 1, 4);
    Buffer laneTable;
    laneTable.create(gpu, lanes::roots * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     true);
    std::memset(laneTable.ptr, 0, laneTable.size);
    auto blank = village::makeClearance({});
    Buffer villageCover;
    villageCover.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, blank.data(),
                        blank.size() * sizeof(uint32_t));
    std::array<uint16_t, side * side> field{};
    for (int j = 0; j < side; ++j) {
        for (int i = 0; i < side; ++i) {
            field[j * side + i] = uint16_t(2050 + 20 * (i - side / 2) + 10 * (j - side / 2));
        }
    }
    heights.upload(gpu, {side, side}, VK_FORMAT_R16_UNORM, field.data(), sizeof(field));
    for (int mode = 0; mode < 3; mode++) {
        bool inland = mode == 1, waves = mode == 2;
        double clearance = waves ? 64. : 256.;
        Camera camera{{0, 0, inland ? 328. : clearance},
                      orientation(0., -.5 * pi),
                      2. * std::atan(.5 * height / clearance)};
        Uniforms state{};
        auto lens = camera.lens(aspect);
        state.sky = {lens,
                     pack(unit({.3, .7, .5}), camera.eye.z * .001),
                     {1, .98, .95, 0},
                     {.21, .25, .32, 12}};
        state.grid = {{side / 2, side / 2, 1.f / side, 1.f / side},
                      {0, 0, float(camera.eye.z), 10}};
        state.mirrorLens = reflectionOf(camera).lens(aspect);
        state.options = {0, 0, inland ? 72.f : 0.f, 1};
        state.breeze = {4.8f, 0, 0, 0};
        for (auto &band : state.waves) {
            band = {1, 0, .01f, .0001f};
        }
        std::array<float, width * height> z{};
        std::array<uint8_t, side * side> mask{};
        if (inland) {
            z.fill(lens.forward.w / 256.f);
            for (int j = 0; j < side; j++) {
                for (int i = 0; i < side; i++) {
                    int level = 114 + 23 * (i - side / 2) - 17 * (j - side / 2);
                    mask[j * side + i] = uint8_t(std::clamp(level, 0, 255));
                }
            }
        } else {
            for (int y = 0; y < height; y++) {
                for (int x = 0; x < width; x++) {
                    auto r = lens.ray(2. * (x + .5) / width - 1., 2. * (y + .5) / height - 1.);
                    double distance = (clearance - .125) / (.125 * r.x + .0625 * r.y - r.z);
                    if (clearance + distance * r.z > 0.) {
                        z[y * width + x] =
                            float(lens.forward.w / (distance * dot(r, lens.forward.xyz())));
                    }
                }
            }
        }
        Image depth, lake, crest;
        depth.upload(gpu, size, VK_FORMAT_R32_SFLOAT, z.data(), sizeof(z));
        lake.upload(gpu, {side, side}, VK_FORMAT_R8_UNORM, mask.data(), sizeof(mask));
        if (waves) {
            crest.create(gpu, size, VK_FORMAT_D32_SFLOAT,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        }
        Comparison pair;
        pair.meshLimits = {168, float(clearance * clearance)};
        pair.create(gpu, {depth,
                          neutral,
                          heights,
                          neutral,
                          neutral,
                          neutral,
                          volume,
                          volume,
                          neutral,
                          array,
                          waves ? crest : depth,
                          lake,
                          neutral,
                          neutral,
                          neutral,
                          neutral,
                          neutral,
                          array,
                          neutral,
                          array,
                          neutral,
                          neutral,
                          neutral,
                          laneTable,
                          villageCover});
        if (waves) {
            std::memcpy(pair.scene.ptr, &state, sizeof(state));
            smokeCrests(gpu, crest, neutral, array, pair.scene);
        }
        pair.verify(gpu, state);
        if (measureBinds && inland) {
            bindCost(gpu, pair);
        } else if (inland) {
            // Jitter leaves a horizontal plane at constant axial depth in
            // the straight-down camera. Only its sampled mask moves.
            radiance(gpu, camera, pair, state, {}, [](const Camera &, const Uniforms &) {});
        }
    }
}

// Re-rasterize the moving mesh at sixteen distinct subpixel locations.
// Retain the native pixel footprint for both materials, and the same
// atmosphere, water and reflection inputs for every tap.
template <class Draw>
void radiance(const Gpu &gpu, Camera origin, Comparison &pair, Uniforms scene, hydroedge::Crop crop,
              Draw draw) {
    constexpr int side = 4;

    struct Mean {
        float rgb[3]{};
        int wet{};
        bool sky{};
    };

    struct Error {
        size_t count{};
        double point{}, area{};

        void add(const Color &a, const Color &b, const Mean &mean) {
            for (int k = 0; k < 3; k++) {
                double ref = mean.rgb[k] / (side * side);
                double p = a.rgb[k] - ref, q = b.rgb[k] - ref;
                point += p * p;
                area += q * q;
            }
            ++count;
        }

        void report(const char *label) const {
            if (!count) {
                throw std::runtime_error("No radiance samples");
            }
            printf("%s %zu · RGB RMS %.8g → %.8g\n", label, count, std::sqrt(point / (3. * count)),
                   std::sqrt(area / (3. * count)));
        }
    };

    const auto native = pair.read(gpu, false);
    const auto area = pair.read(gpu, true);
    std::vector<Mean> reference(area.size());
    const auto [width, height] = pair.size;
    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            Camera camera = origin;
            camera.offsetX += (2. * (x + .5) / side - 1.) / width;
            camera.offsetY += (2. * (y + .5) / side - 1.) / height;
            scene.sky.lens = camera.lens(double(width) / height);
            scene.options.y = 0;
            draw(camera, scene);
            std::memcpy(pair.scene.ptr, &scene, sizeof(scene));
            auto tap = pair.read(gpu, false);
            scene.options.y = 1;
            std::memcpy(pair.scene.ptr, &scene, sizeof(scene));
            auto label = pair.read(gpu, false);
            for (size_t i = 0; i < reference.size(); i++) {
                Mean &r = reference[i];
                for (int k = 0; k < 3; k++) {
                    if (!std::isfinite(float(tap[i].rgb[k]))) {
                        throw std::runtime_error("Non-finite reference");
                    }
                    r.rgb[k] += float(tap[i].rgb[k]);
                }
                r.sky |= label[i].rgb[0] > 0;
                r.wet += label[i].rgb[2] > 0;
            }
        }
    }
    Error mixed, all, local;
    for (size_t i = 0; i < reference.size(); i++) {
        const Mean &r = reference[i];
        if (!r.sky) {
            all.add(native[i], area[i], r);
            if (r.wet && r.wet < side * side) {
                mixed.add(native[i], area[i], r);
                if (crop.contains(i % width, i / width)) {
                    local.add(native[i], area[i], r);
                }
            }
        }
    }
    printf("%u×%u × %d native linear HDR samples\n", width, height, side * side);
    mixed.report("mixed");
    if (crop.width) {
        local.report("crop mixed");
    }
    all.report("all");
}

void bench(const Gpu &gpu, std::string_view name, bool native) {
    bool route = name == "fin" || name == "down";
    View v = reference(name == "bank" || name == "skim" ? "vatn" : route ? "olden" : name);
    Terrain field;
    if (route) {
        Settings settings;
        settings.single = true;
        settings.mount = 1;
        settings.size = {2560, 1440};
        loadWorld(field, settings);
        Journey journey(field, settings);
        for (int i = 0; i < 19 * Timeline::hz; ++i) {
            journey.step({});
        }
        if (name == "down") {
            journey.look(0., rad(-48.), 0.);
        }
        journey.sample(0.);
        v.scene = journey.scene;
        v.extent = settings.size;
    } else {
        field.load({&v.map, 1}, 1);
    }
    if (name == "bank") {
        v.scene.camera = {{7200., 9690., 680.}, orientation(rad(-66), rad(-20), rad(29)), rad(53)};
        v.scene.density = 168;
        v.extent = {1280, 720};
    }
    if (name == "skim") {
        v.scene.camera = {
            {-4520., 8620., 49.}, orientation(rad(126.87), rad(-16.), rad(17)), rad(53)};
        v.scene.density = 168;
        v.scene.time = 12.;
        v.extent = {1280, 720};
    }
    v.scene.temporal = false;
    v.scene.aircraft.visible = false;
    // Keep the original terrain prepass intact. Later visible meshes
    // would otherwise overwrite depth before the measured redispatches.
    v.scene.surfaceMask = true;
    Renderer r;
    r.create(gpu, field, native || route ? v.extent : VkExtent2D{1920, 1080});
    auto cmd = gpu.begin();
    r.record(cmd, 0, field, v.scene);
    gpu.finish(cmd);
    if (r.depth.use.layout != sampled.layout) {
        throw std::runtime_error("Expected a readable terrain depth prepass");
    }
    Comparison pair;
    pair.create(gpu,
                {r.depth,       r.sky.view,     r.relief.heights, r.shadow.field,  r.climate,
                 r.rock,        r.scatter,      r.through,        r.mirror,        r.filters.map,
                 r.crestZ,      r.lakeMask,     r.aircraft.map,   r.vegetation,    r.clouds.shade,
                 r.clouds.view, r.basins.coast, r.regionalCover,  r.basins.optics, r.grass,
                 r.plots,       r.talus,        r.strata,         r.laneTable,     r.villages.cover});
    Uniforms scene;
    std::memcpy(&scene, r.uniforms.ptr, sizeof(scene));
    pair.meshLimits = {float(v.scene.density),
                       float(r.relief.tiles.clearance2(field, v.scene.camera.eye))};
    pair.verify(gpu, scene);
    if (native) {
        radiance(gpu, v.scene.camera, pair, scene, hydroedge::nativeCrop(name),
                 [&](const Camera &camera, const Uniforms &sample) {
                     auto record = gpu.begin();
                     if (camera.eye.z < 128.) {
                         std::memcpy(r.uniforms.ptr, &sample, sizeof(sample));
                         drawCrests(record, r.crestZ, r.crests, r.relief.indices);
                     }
                     r.relief.draw(record, 0, field, r.depth, camera, v.scene.density);
                     r.depth.transition(record, sampled);
                     gpu.finish(record);
                 });
        return;
    }
    printf("%u×%u land.comp\n", pair.size.width, pair.size.height);
    hydroedge::times(
        gpu, [&](VkCommandBuffer buffer, bool filtered) { pair.dispatch(buffer, filtered); });
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 2 && !(argc == 3 && std::string_view(argv[1]) == "native")) {
        throw std::runtime_error(
            "Expected smoke | bind | [native] vatn | olden | bank | skim | fin | down");
    }
    Gpu gpu;
    gpu.open();
    std::string_view mode = argv[1];
    if (mode == "smoke" || mode == "bind") {
        smoke(gpu, mode == "bind");
    } else {
        bench(gpu, argv[argc - 1], mode == "native");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
