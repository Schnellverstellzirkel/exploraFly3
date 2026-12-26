#include "renderer.hpp"
#include "stamp.hpp"
#include "cache.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

using namespace fly;
using resident_lab::Clock;

namespace {
using Bytes = VkDeviceSize;

double ms(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct Cost {
    size_t count{};
    double total{}, highest{};

    void add(Clock::time_point begin) {
        ++count;
        double t = ms(begin);
        total += t;
        highest = std::max(highest, t);
    }

    void dump(const char *name) const {
        std::printf("cost,%s,%zu,%.3f,%.3f\n", name, count, total, highest);
    }
};

struct Totals {
    size_t calls{}, active{};
    Bytes live{}, peak{}, cumulative{};

    void add(Bytes n) {
        ++calls;
        ++active;
        live += n;
        peak = std::max(peak, live);
        cumulative += n;
    }

    void remove(Bytes n) {
        --active;
        live -= n;
    }

    void dump(const char *name) const {
        std::printf("memory,%s,%zu,%zu,%llu,%llu,%llu\n", name, calls, active,
                    (unsigned long long)live, (unsigned long long)peak,
                    (unsigned long long)cumulative);
    }
};

struct Event {
    VkDeviceMemory handle{};
    Bytes bytes{};
    uint32_t type{};
    const char *name{};
    double birth{}, death{};
    uint32_t width{}, height{};
};

struct Trace {
    bool active{}, budget{};
    VkPhysicalDeviceMemoryProperties info{};
    Totals all, byHeap[VK_MAX_MEMORY_HEAPS];
    Event events[1024]{};
    Clock::time_point start{};
    Cost allocations, release, queue, wait, compute, graphics;

    Event &find(VkDeviceMemory memory) {
        for (size_t i = all.calls; i > 0; --i) {
            if (events[i - 1].handle == memory) {
                return events[i - 1];
            }
        }
        std::abort();
    }

    void add(VkDeviceMemory memory, const VkMemoryAllocateInfo &data) {
        if (all.calls == std::size(events)) {
            std::abort();
        }
        auto &event = events[all.calls];
        event.handle = memory;
        event.bytes = data.allocationSize;
        event.type = data.memoryTypeIndex;
        event.birth = ms(start);
        all.add(event.bytes);
        byHeap[info.memoryTypes[event.type].heapIndex].add(event.bytes);
    }

    void free(VkDeviceMemory memory) {
        auto &event = find(memory);
        event.death = ms(start);
        event.handle = VK_NULL_HANDLE;
        all.remove(event.bytes);
        byHeap[info.memoryTypes[event.type].heapIndex].remove(event.bytes);
    }

    void tag(const char *name, const Image &image) {
        if (!image.memory) {
            return;
        }
        auto &e = find(image.memory);
        e.name = name;
        e.width = image.extent.width;
        e.height = image.extent.height;
    }

    void tag(const char *name, const Buffer &buffer) {
        if (buffer.memory) {
            find(buffer.memory).name = name;
        }
    }

    void open(const Gpu &gpu) {
        vkGetPhysicalDeviceMemoryProperties(gpu.physical, &info);
        uint32_t n = 0;
        VK_TRY(vkEnumerateDeviceExtensionProperties(gpu.physical, nullptr, &n, nullptr));
        std::vector<VkExtensionProperties> exts(n);
        VK_TRY(vkEnumerateDeviceExtensionProperties(gpu.physical, nullptr, &n, exts.data()));
        auto has = [&](const char *name) {
            return std::any_of(exts.begin(), exts.end(),
                               [&](const auto &e) { return !std::strcmp(e.extensionName, name); });
        };
        budget = has(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
        for (unsigned i = 0; i < info.memoryHeapCount; ++i) {
            const auto &h = info.memoryHeaps[i];
            std::printf("heap,%u,%llu,%u\n", i, (unsigned long long)h.size, h.flags);
        }
        for (unsigned i = 0; i < info.memoryTypeCount; ++i) {
            const auto &t = info.memoryTypes[i];
            std::printf("type,%u,%u,%u\n", i, t.heapIndex, t.propertyFlags);
        }
        bool external = has(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
        std::printf("extensions,budget=%d,host-memory=%d,host-copy=%d\n", int(budget),
                    int(external), int(has("VK_EXT_host_image_copy")));
        if (external) {
            VkPhysicalDeviceExternalMemoryHostPropertiesEXT host{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
            VkPhysicalDeviceProperties2 props{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            props.pNext = &host;
            vkGetPhysicalDeviceProperties2(gpu.physical, &props);
            VkPhysicalDeviceExternalBufferInfo src{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
            src.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            src.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
            VkExternalBufferProperties ext{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
            vkGetPhysicalDeviceExternalBufferProperties(gpu.physical, &src, &ext);
            std::printf("import,align=%llu,features=%u\n",
                        (unsigned long long)host.minImportedHostPointerAlignment,
                        ext.externalMemoryProperties.externalMemoryFeatures);
        }
        active = true;
    }

    void status(const Gpu &gpu, const char *label) const {
        if (budget) {
            VkPhysicalDeviceMemoryBudgetPropertiesEXT b{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
            VkPhysicalDeviceMemoryProperties2 m{
                VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
            m.pNext = &b;
            vkGetPhysicalDeviceMemoryProperties2(gpu.physical, &m);
            for (unsigned i = 0; i < info.memoryHeapCount; ++i) {
                std::printf("usage,%s,%u,%llu,%llu\n", label, i, (unsigned long long)b.heapUsage[i],
                            (unsigned long long)b.heapBudget[i]);
            }
        }
        if (auto f = std::fopen("/proc/self/status", "r")) {
            char line[256];
            while (std::fgets(line, sizeof line, f)) {
                if (!std::strncmp(line, "VmRSS:", 6) || !std::strncmp(line, "VmHWM:", 6) ||
                    !std::strncmp(line, "RssAnon:", 8)) {
                    std::printf("process,%s,%s", label, line);
                }
            }
            std::fclose(f);
        }
    }

    void report(const Renderer &r, const Terrain &field) {
#define LABEL(member) tag(#member, r.member)
        LABEL(relief.heights);
        LABEL(relief.indices);
        LABEL(relief.instances);
        LABEL(sky.direct);
        LABEL(sky.indirect);
        LABEL(sky.view);
        LABEL(waterSky.view);
        LABEL(clouds.eddies);
        LABEL(clouds.body);
        LABEL(clouds.shade);
        LABEL(clouds.flux);
        LABEL(clouds.slabs);
        LABEL(clouds.source);
        LABEL(clouds.view);
        LABEL(clouds.mirror);
        LABEL(aircraft.map);
        LABEL(aircraft.lettering);
        LABEL(aircraft.scales);
        LABEL(aircraft.stencils);
        LABEL(aircraft.geometry);
        LABEL(villages.geometry);
        LABEL(villages.instances);
        LABEL(shore.geometry);
        LABEL(shore.groups);
        LABEL(shore.stream);
        LABEL(waves.seed);
        LABEL(waves.rows);
        LABEL(waves.surface);
        LABEL(filters.map);
        LABEL(basins.coast);
        LABEL(basins.optics);
        LABEL(shadow.field);
        LABEL(scatter);
        LABEL(through);
        LABEL(mirrorZ);
        LABEL(mirror);
        LABEL(panorama);
        LABEL(lakeMask);
        LABEL(crestZ);
        LABEL(rock);
        LABEL(climate);
        LABEL(depth);
        LABEL(hdr);
        LABEL(final);
        LABEL(vegetation);
        LABEL(regionalCover);
        LABEL(grass);
        LABEL(paint);
        LABEL(plots);
        LABEL(laneTable);
        LABEL(uniforms);
        LABEL(optics.history[0]);
        LABEL(optics.history[1]);
#undef LABEL
        all.dump("all");
        for (unsigned i = 0; i < info.memoryHeapCount; ++i) {
            char name[16];
            std::snprintf(name, sizeof(name), "heap%u", i);
            byHeap[i].dump(name);
        }
        for (size_t i = 0; i < all.calls; ++i) {
            const auto &e = events[i];
            std::printf("allocation,%zu,%s,%u,%llu,%.3f,%.3f,%u,%u\n", i,
                        e.name     ? e.name
                        : e.handle ? "other"
                                   : "temporary",
                        e.type, (unsigned long long)e.bytes, e.birth, e.death, e.width, e.height);
        }
        graphics.dump("graphics");
        compute.dump("compute");
        allocations.dump("allocations");
        release.dump("release");
        queue.dump("submit");
        wait.dump("wait");
        size_t tree = 0;
        for (auto &t : r.relief.tiles.trees) {
            tree += t.nodes.capacity() * sizeof(Range);
        }
        std::printf("cpu,terrain=%zu,tree=%zu,lakes=%zu,renderer=%zu\n",
                    field.values.capacity() * sizeof(uint16_t), tree,
                    r.lakes.capacity() * sizeof(Lake), sizeof(Renderer));
    }
} trace;

resident_lab::CacheProbe cacheProbe;
} // namespace

extern "C" VkResult __real_vkAllocateMemory(VkDevice, const VkMemoryAllocateInfo *,
                                            const VkAllocationCallbacks *, VkDeviceMemory *);

extern "C" VkResult __wrap_vkAllocateMemory(VkDevice d, const VkMemoryAllocateInfo *info,
                                            const VkAllocationCallbacks *a, VkDeviceMemory *out) {
    auto t = Clock::now();
    auto result = __real_vkAllocateMemory(d, info, a, out);
    if (trace.active && result == VK_SUCCESS) {
        trace.allocations.add(t);
        trace.add(*out, *info);
    }
    return result;
}

extern "C" void __real_vkFreeMemory(VkDevice, VkDeviceMemory, const VkAllocationCallbacks *);

extern "C" void __wrap_vkFreeMemory(VkDevice d, VkDeviceMemory m, const VkAllocationCallbacks *a) {
    auto t = Clock::now();
    __real_vkFreeMemory(d, m, a);
    if (trace.active && m) {
        trace.release.add(t);
        trace.free(m);
    }
}

#define PROFILE_CALL(name, field, decl, call)                                                      \
    extern "C" VkResult __real_##name decl;                                                        \
    extern "C" VkResult __wrap_##name decl {                                                       \
        auto t = Clock::now();                                                                     \
        auto result = __real_##name call;                                                          \
        if (trace.active)                                                                          \
            trace.field.add(t);                                                                    \
        return result;                                                                             \
    }
PROFILE_CALL(vkQueueSubmit2, queue, (VkQueue q, uint32_t n, const VkSubmitInfo2 *info, VkFence f),
             (q, n, info, f))
PROFILE_CALL(vkQueueWaitIdle, wait, (VkQueue q), (q))
#define PROFILE_PIPELINE(name, field, decl)                                                        \
    extern "C" VkResult __real_##name decl;                                                        \
    extern "C" VkResult __wrap_##name decl {                                                       \
        auto t = Clock::now();                                                                     \
        auto result = cacheProbe.run(__real_##name, d, c, n, info, a, out);                        \
        if (trace.active)                                                                          \
            trace.field.add(t);                                                                    \
        return result;                                                                             \
    }
PROFILE_PIPELINE(vkCreateComputePipelines, compute,
                 (VkDevice d, VkPipelineCache c, uint32_t n,
                  const VkComputePipelineCreateInfo *info, const VkAllocationCallbacks *a,
                  VkPipeline *out))
PROFILE_PIPELINE(vkCreateGraphicsPipelines, graphics,
                 (VkDevice d, VkPipelineCache c, uint32_t n,
                  const VkGraphicsPipelineCreateInfo *info, const VkAllocationCallbacks *a,
                  VkPipeline *out))
#undef PROFILE_CALL
#undef PROFILE_PIPELINE

int main(int argc, char **argv) try {
    if (argc < 5) {
        std::fprintf(stderr, "usage: resident-heap WIDTH HEIGHT COLUMNS FILE... (use - for sea)\n");
        return 2;
    }
    VkExtent2D extent{uint32_t(std::atoi(argv[1])), uint32_t(std::atoi(argv[2]))};
    std::vector<const char *> paths;
    for (int i = 4; i < argc; ++i) {
        paths.push_back(!std::strcmp(argv[i], "-") ? nullptr : argv[i]);
    }
    resident_lab::Mark stamp;
    Terrain field;
    field.load(paths, std::atoi(argv[3]));
    stamp.elapsed("terrain");
    Gpu gpu;
    gpu.open();
    stamp.elapsed("device");
    trace.open(gpu);
    trace.status(gpu, "open");
    {
        Renderer renderer;
        resident_lab::Mark phase;
        trace.start = Clock::now();
        renderer.create(gpu, field, extent);
        phase.elapsed("renderer");
        trace.status(gpu, "create");
        trace.report(renderer, field);
        cacheProbe.report();
        auto count = trace.all.calls;
        Scene scene;
        scene.sensor.automatic = true;
        auto cmd = gpu.begin();
        renderer.record(cmd, 0, field, scene);
        gpu.finish(cmd);
        phase.elapsed("frame+report");
        trace.status(gpu, "frame");
        if (count != trace.all.calls) {
            throw std::runtime_error("First frame allocated application memory");
        }
    }
    trace.status(gpu, "retired");
    trace.all.dump("retired");
    if (trace.all.live || trace.all.active) {
        throw std::runtime_error("Unreleased GPU allocations");
    }
    trace.active = false;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 3;
}
