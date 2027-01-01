#include "resident_resize.hpp"
#include "renderer.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <stdexcept>
#include <tuple>

using namespace fly;

namespace {
using Clock = std::chrono::steady_clock;

struct Stats {
    size_t bytes{}, allocations{}, submissions{};
} counts;

unsigned failAtView{};

void require(bool ok, const char *reason) {
    if (!ok) {
        throw std::runtime_error(reason);
    }
}

double elapsed(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

auto immutable(const Renderer &r) {
    return std::tuple{r.panorama.handle,          r.surround.pipeline,
                      r.clouds.rays.pipeline,     r.relief.heights.handle,
                      r.shadow.field.handle,      r.sky.view.handle,
                      r.basins.coast.handle,      r.lakeMask.handle,
                      r.climate.handle,           r.vegetation.handle,
                      r.aircraft.geometry.handle, r.shore.geometry.handle,
                      r.shore.contact.pipeline,   r.villages.surface.pipeline,
                      r.villages.shade.pipeline,  r.villages.geometry.handle,
                      r.shade.pipeline,           r.reflection.pipeline,
                      r.display.pipeline,         r.optics.pass[0].pipeline,
                      r.optics.pass[1].pipeline,  r.optics.meterPass().pipeline,
                      r.forest.reduceDepth.pipeline};
}

auto targets(const Renderer &r) {
    return std::tuple{r.clouds.view.handle,
                      r.clouds.mirror.handle,
                      r.depth.handle,
                      r.hdr.handle,
                      r.final.handle,
                      r.crestZ.handle,
                      r.mirror.handle,
                      r.mirrorZ.handle,
                      r.forest.depthTiles.handle,
                      r.optics.history[0].handle,
                      r.optics.history[1].handle,
                      r.recording[0].handle,
                      r.recording[1].handle,
                      r.mirrorMips[0].view,
                      r.mirrorMips[3].view};
}

std::vector<uint8_t> render(const Gpu &gpu, Renderer &r, const Terrain &field, Frame &frame,
                            Scene scene, bool direct = false) {
    auto dims = r.hdr.extent;
    size_t bytes = 4ull * dims.width * dims.height;
    Buffer copy;
    copy.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Image target;
    VkImageMemoryBarrier2 begin{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    if (direct) {
        target.create(gpu, dims, VK_FORMAT_R8G8B8A8_UNORM,
                      VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        begin.dstStageMask = storeOnly.stage;
        begin.dstAccessMask = storeOnly.access;
        begin.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        begin.newLayout = storeOnly.layout;
        begin.srcQueueFamilyIndex = begin.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        begin.image = target.handle;
        begin.subresourceRange = target.range;
        frame.screen = {&begin, target.view, dims};
    }
    auto cmd = frame.begin();
    r.record(cmd, frame.index, field, scene, &frame);
    require(direct == frame.screen.direct, "Wrong display path");
    if (direct) {
        target.use = storeOnly;
    }
    (direct ? target : r.final).readback(cmd, copy);
    frame.submit();
    frame.wait();
    frame.screen = {};
    auto p = static_cast<uint8_t *>(copy.ptr);
    return {p, p + bytes};
}

void check(const Gpu &gpu, Renderer &r, const Terrain &field) {
    constexpr VkExtent2D initial{384, 216};
    auto cache = immutable(r);
    auto previous = targets(r);
    Frames frames;
    frames.create(gpu, false);
    Scene scene;
    scene.sensor.automatic = true;
    scene.camera = {{-4400, 9230, 59}, orientation(rad(113), rad(-3)), rad(52)};
    if (field.regions.at(0, 0) == Region::olden) {
        scene.camera = {{5009.4529, 5600.4988, 985.7964},
                        orientation(rad(184.782), rad(-12.6264), rad(-1.8058)),
                        rad(47.392755)};
    }
    auto ref = render(gpu, r, field, frames.slots[0], scene, true);
    require(r.optics.write == 1 && r.optics.sampling.cut(), "Invalid first sample");
    counts = {};
    resizeRenderer(r, gpu, initial);
    resizeRenderer(r, gpu, {0, 240});
    bool bad = false;
    try {
        resizeRenderer(r, gpu, {UINT32_MAX, 32});
    } catch (const std::invalid_argument &) {
        bad = true;
    }
    require(bad && !counts.allocations && targets(r) == previous && r.optics.write == 1,
            "No-op resize altered the renderer");
    // Inject failure in the last mip view while all replacements exist.
    unsigned cloudViews = r.clouds.rays.pipeline ? 2u : 0u;
    unsigned tileViews = r.forest.reduceDepth.pipeline ? 1u : 0u;
    failAtView = 14 + cloudViews + tileViews;
    bool failed = false;
    try {
        resizeRenderer(r, gpu, {550, 313});
    } catch (const std::runtime_error &) {
        failed = true;
    }
    require(!failAtView && failed && targets(r) == previous && r.optics.write == 1,
            "Failed resize corrupted previous state");
    render(gpu, r, field, frames.slots[1], scene);
    require(!r.optics.sampling.cut(), "Stale or missing history");
    constexpr VkExtent2D sizes[] = {{383, 215}, {227, 383}, {647, 363}, {321, 229}, initial};
    int i = 0;
    for (auto size : sizes) {
        auto mirror = r.mirror.handle;
        auto tiles = r.forest.depthTiles.handle;
        counts = {};
        auto start = Clock::now();
        resizeRenderer(r, gpu, size);
        std::printf("Resize %u × %u · %.3f ms · %zu allocations · %.2f MiB\n", size.width,
                    size.height, elapsed(start), counts.allocations, counts.bytes / 1048576.);
        auto expected = (i ? 10u + tileViews : 8u) + cloudViews;
        require(!counts.submissions && counts.allocations == expected,
                "Unexpected resize cost");
        require((r.mirror.handle == mirror) == !i, "Incorrect rounded mirror reuse");
        if (tileViews) {
            auto &grid = r.forest.depthTiles;
            require((grid.handle == tiles) == !i && grid.extent.width == (size.width + 15) / 16 &&
                        grid.extent.height == (size.height + 15) / 16,
                    "Incorrect canopy depth grid after resize");
        }
        require(immutable(r) == cache && !r.optics.write, "Static resource or history changed");
        if (r.villages.shade.pipeline) {
            for (auto bound : r.villages.receivers) {
                require(bound == r.depth.view, "Stale village receiver");
            }
        }
        auto fresh = render(gpu, r, field, frames.slots[i % 2], scene, i % 2);
        require(r.optics.sampling.cut(), "Missing temporal restart");
        if (i == 4) {
            require(fresh == ref, "Capture after roundtrip resize differs");
        }
        auto glasses = scene;
        glasses.sensor.glasses = true;
        render(gpu, r, field, frames.slots[0], glasses, true);
        glasses.time += .02;
        render(gpu, r, field, frames.slots[1], glasses, false);
        require(r.predicting, "Missing footage prediction");
        Scene raw = scene;
        raw.temporal = false;
        raw.sensor.automatic = false;
        auto a = render(gpu, r, field, frames.slots[1], raw, true);
        auto b = render(gpu, r, field, frames.slots[1], raw, false);
        require(a == b, "Direct and fallback differ");
        if (r.clouds.rays.pipeline) {
            require(r.clouds.hasMirrorDepth, "Missing reflected cloud depth");
            r.clouds.hasMirrorDepth = false;
            auto unculled = render(gpu, r, field, frames.slots[1], raw);
            r.clouds.hasMirrorDepth = true;
            require(b == unculled, "Reflected cloud culling changed visible pixels");
        }
        require(!r.predicting, "Stale footage prediction");
        ++i;
    }
    std::printf("Resize round trip · %zu exact bytes · direct/fallback, rollback, metering and "
                "temporal cuts\n",
                ref.size());
}
} // namespace

extern "C" VkResult __real_vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *,
                                            const VkAllocationCallbacks *, VkDeviceMemory *);

extern "C" VkResult __wrap_vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *info,
                                            const VkAllocationCallbacks *a, VkDeviceMemory *out) {
    counts.bytes += info->allocationSize;
    ++counts.allocations;
    return __real_vkAllocateMemory(d, info, a, out);
}

extern "C" VkResult __real_vkQueueSubmit2(VkQueue, uint32_t, const VkSubmitInfo2 *, VkFence);

extern "C" VkResult __wrap_vkQueueSubmit2(VkQueue q, uint32_t n, const VkSubmitInfo2 *info,
                                          VkFence f) {
    ++counts.submissions;
    return __real_vkQueueSubmit2(q, n, info, f);
}

extern "C" VkResult __real_vkCreateImageView(VkDevice, const VkImageViewCreateInfo *,
                                             const VkAllocationCallbacks *, VkImageView *);

extern "C" VkResult __wrap_vkCreateImageView(VkDevice d, const VkImageViewCreateInfo *info,
                                             const VkAllocationCallbacks *a, VkImageView *out) {
    if (failAtView && !--failAtView) {
        *out = VK_NULL_HANDLE;
        return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    }
    return __real_vkCreateImageView(d, info, a, out);
}

int main(int argc, char **argv) try {
    Gpu gpu;
    gpu.open();
    Terrain field;
    if (argc > 2) {
        field.load({argv + 2, 1}, 1);
    } else {
        field.loadFjord();
    }
    static_assert(Renderer::captureExtent({2560, 1440}).width == 1920);
    static_assert(Renderer::captureExtent({3840, 2160}).height == 1080);
    static_assert(Renderer::captureExtent({1920, 1080}).width == 1920);
    static_assert(Renderer::captureExtent({1366, 768}).height == 768);
    Renderer r;
    counts = {};
    auto start = Clock::now();
    r.create(gpu, field, {384, 216});
    std::printf("Renderer creation · %.2f ms · %zu VkDeviceMemory allocations · %.2f MiB "
                "cumulative · %zu submissions\n",
                elapsed(start), counts.allocations, counts.bytes / 1048576., counts.submissions);
    check(gpu, r, field);
    for (int i = 0; i < (argc > 1 ? std::atoi(argv[1]) : 0); ++i) {
        auto dims = i % 2 ? VkExtent2D{1366, 768} : VkExtent2D{1920, 1080};
        start = Clock::now();
        counts = {};
        resizeRenderer(r, gpu, dims);
        std::printf("repeat,%u,%.3f,%zu\n", dims.width, elapsed(start), counts.bytes);
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
