// Device-only measurements. No surface, presentation, or changes to game passes.
#include "crowns.hpp"
#include "frames.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::duration<double, std::milli>;
constexpr unsigned chunkBytes = 128 * sizeof(PackedCrown), chunks = 32768,
                   bytes = chunkBytes * chunks;
constexpr unsigned maxRead = 16384, maxCopy = 1024;
constexpr auto readStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
constexpr auto storageRead = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
constexpr auto storageWrite = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
constexpr auto transfer = VK_PIPELINE_STAGE_2_COPY_BIT;
constexpr auto transferWrite = VK_ACCESS_2_TRANSFER_WRITE_BIT;
constexpr auto transferRead = VK_ACCESS_2_TRANSFER_READ_BIT;
constexpr auto usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
constexpr auto mapped = VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT;
constexpr auto local = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

void barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 from, VkAccessFlags2 a,
             VkPipelineStageFlags2 to, VkAccessFlags2 b) {
    VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    memory.srcStageMask = from;
    memory.srcAccessMask = a;
    memory.dstStageMask = to;
    memory.dstAccessMask = b;
    VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dependency.memoryBarrierCount = 1;
    dependency.pMemoryBarriers = &memory;
    vkCmdPipelineBarrier2(cmd, &dependency);
}

bool localMap(const Gpu &gpu, Buffer &out) {
    out.device = gpu.device;
    out.size = bytes;
    VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    info.size = bytes;
    info.usage = usage;
    VK_TRY(vkCreateBuffer(gpu.device, &info, nullptr, &out.handle));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(gpu.device, out.handle, &req);
    auto hostType = gpu.memoryType(req.memoryTypeBits, mapped, VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    auto deviceType = gpu.memoryType(req.memoryTypeBits, local);
    VkPhysicalDeviceMemoryProperties heaps;
    vkGetPhysicalDeviceMemoryProperties(gpu.physical, &heaps);
    auto report = [&](const char *name, uint32_t index) {
        auto type = heaps.memoryTypes[index];
        printf("%s type %u heap %u flags 0x%x\n", name, index, type.heapIndex, type.propertyFlags);
    };
    report("host", hostType);
    report("device", deviceType);
    auto index = gpu.memoryType(req.memoryTypeBits, mapped, local);
    if (!(heaps.memoryTypes[index].propertyFlags & local)) {
        puts("No coherent device-local mapping");
        return false;
    }
    report("mapped-local", index);
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    alloc.memoryTypeIndex = index;
    alloc.allocationSize = req.size;
    VK_TRY(vkAllocateMemory(gpu.device, &alloc, nullptr, &out.memory));
    VK_TRY(vkBindBufferMemory(gpu.device, out.handle, out.memory, 0));
    VK_TRY(vkMapMemory(gpu.device, out.memory, 0, bytes, 0, &out.ptr));
    return true;
}

struct Samples {
    std::vector<double> data;

    void print(const char *label) {
        if (data.empty()) {
            return;
        }
        std::sort(data.begin(), data.end());
        auto q = [&](double f) { return data[size_t(f * double(data.size() - 1))]; };
        printf(" %s %.5f/%.5f/%.5f", label, q(.5), q(.95), q(1));
    }
};

struct Probe {
    Gpu gpu;
    Buffer host, device, direct, payload, slots, digest, readback;
    Pass scatter;
    Pass reads[3];
    Frame frame;
    unsigned ways;
    bool test;
    const char *names[3]{"host", "device", "mapped-local"};
    const char *moves[3]{"vkCopy", "compute", "mapped-local"};

    explicit Probe(bool check) : test(check) {
        gpu.open();
        if (!gpu.timerBits) {
            throw std::runtime_error("Need timestamps");
        }
        frame.create(gpu, 0, true);
        host.create(gpu, bytes, usage, true);
        auto p = static_cast<uint32_t *>(host.ptr);
        uint32_t v = 0x6d68dcb3u;
        for (unsigned i = 0; i < bytes / 4; i++) {
            v = 1664525u * v + 1013904223u;
            p[i] = v;
        }
        device.upload(gpu, usage, host.ptr, bytes);
        ways = localMap(gpu, direct) ? 3 : 2;
        if (ways == 3) {
            std::memcpy(direct.ptr, host.ptr, bytes);
        }
        payload.create(gpu, maxCopy * chunkBytes, usage, true);
        slots.create(gpu, maxCopy * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        digest.create(gpu, maxRead * 32 * 4, usage, false);
        readback.create(gpu, digest.size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        Buffer *src[] = {&host, &device, &direct};
        for (unsigned i = 0; i < ways; i++) {
            reads[i].compute(gpu, "crowns-test.comp", {storage(*src[i]), storage(digest)},
                             sizeof(uint32_t));
        }
        scatter.compute(gpu, "crowns-copy.comp",
                        {storage(payload), storage(device), storage(slots)});
    }

    void collect(VkCommandBuffer cmd, Buffer &from, std::span<const VkBufferCopy> regions) {
        vkCmdCopyBuffer(cmd, from.handle, readback.handle, uint32_t(regions.size()),
                        regions.data());
        barrier(cmd, transfer, transferWrite, VK_PIPELINE_STAGE_2_HOST_BIT,
                VK_ACCESS_2_HOST_READ_BIT);
    }

    void load(unsigned groups) {
        Samples times[3];
        for (unsigned trial = 0; trial < (test ? 2u : 72u); trial++) {
            auto first = uint32_t(trial * 331);
            for (unsigned k = 0; k < ways; k++) {
                unsigned i = (k + trial) % ways;
                auto cmd = frame.begin();
                reads[i].bind(cmd, 0, &first);
                vkCmdDispatch(cmd, groups, 1, 1);
                frame.mark("read");
                if (test) {
                    barrier(cmd, readStage, storageWrite, transfer, transferRead);
                    VkBufferCopy area{0, 0, groups * 32 * 4};
                    collect(cmd, digest, {&area, 1});
                }
                frame.submit();
                frame.wait();
                if (test) {
                    auto p = static_cast<const PackedCrown *>(host.ptr);
                    auto r = static_cast<const uint32_t *>(readback.ptr);
                    for (unsigned t = 0; t < groups * 32; t++) {
                        unsigned base = 128 * ((first + 257 * (t / 32)) & (chunks - 1)) + t % 32;
                        uint32_t x = 0, y = 0;
                        for (unsigned u = 0; u < 128; u += 32) {
                            x += p[base + u].site;
                            y += p[base + u].size;
                        }
                        if ((x ^ y) != r[t]) {
                            throw std::runtime_error("Mismatched shader read");
                        }
                    }
                } else if (trial >= 8) {
                    times[i].data.push_back(frame.report.ms[0]);
                }
            }
        }
        if (!test) {
            printf("Read %u KiB", groups);
            for (unsigned i = 0; i < ways; i++) {
                times[i].print(names[i]);
            }
            puts("");
        }
    }

    void write(unsigned groups, unsigned regions) {
        Samples cpu[3], record[3], times[3];
        std::vector<VkBufferCopy> send(regions), receive(regions);
        auto jumps = static_cast<uint32_t *>(slots.ptr);
        unsigned len = groups / regions;
        for (unsigned trial = 0; trial < (test ? 2u : 72u); trial++) {
            for (unsigned j = 0; j < regions; j++) {
                auto src = j * len, dst = ((j * 53 + trial * 7) % (chunks / len)) * len;
                send[j] = {src * chunkBytes, dst * chunkBytes, len * chunkBytes};
                receive[j] = {dst * chunkBytes, src * chunkBytes, len * chunkBytes};
                for (unsigned n = 0; n < len; n++) {
                    jumps[src + n] = dst + n;
                }
            }
            for (unsigned k = 0; k < ways; k++) {
                unsigned i = (k + trial) % ways;
                auto src = static_cast<const char *>(host.ptr) +
                           ((trial * 3 + i) % (chunks / groups)) * groups * chunkBytes;
                auto start = Clock::now();
                if (i == 2) {
                    for (auto area : send) {
                        auto dst = static_cast<char *>(direct.ptr) + area.dstOffset;
                        std::memcpy(dst, src + area.srcOffset, area.size);
                    }
                } else {
                    std::memcpy(payload.ptr, src, groups * chunkBytes);
                }
                std::atomic_thread_fence(std::memory_order_seq_cst);
                auto filled = Clock::now();
                auto cmd = frame.begin();
                auto begin = Clock::now();
                if (i == 0) {
                    vkCmdCopyBuffer(cmd, payload.handle, device.handle, regions, send.data());
                } else if (i == 1) {
                    scatter.bind(cmd, 0);
                    vkCmdDispatch(cmd, groups, 1, 1);
                }
                if (i < 2) {
                    barrier(cmd, i ? readStage : transfer, i ? storageWrite : transferWrite,
                            test ? transfer : readStage, test ? transferRead : storageRead);
                }
                auto finished = Clock::now();
                frame.mark("write");
                if (test) {
                    collect(cmd, i == 2 ? direct : device, receive);
                }
                frame.submit();
                frame.wait();
                if (test) {
                    if (std::memcmp(readback.ptr, src, groups * chunkBytes)) {
                        throw std::runtime_error("Transfer mismatch");
                    }
                } else if (trial >= 8) {
                    cpu[i].data.push_back(Milliseconds(filled - start).count());
                    record[i].data.push_back(Milliseconds(finished - begin).count());
                    times[i].data.push_back(frame.report.ms[0]);
                }
            }
        }
        if (!test) {
            for (unsigned i = 0; i < ways; i++) {
                printf("Upload %u KiB %u runs %s", groups, regions, moves[i]);
                cpu[i].print("host");
                if (i < 2) {
                    record[i].print("record");
                    times[i].print("GPU");
                }
                puts("");
            }
        }
    }
};
} // namespace

int main(int argc, char **argv) try {
    bool test = argc < 2 || std::string_view(argv[1]) != "bench";
    Probe probe(test);
    for (unsigned groups : {1024, 4096, 16384}) {
        probe.load(groups);
    }
    for (unsigned groups : {512, 1024}) {
        for (unsigned regions : {1, 128, 512}) {
            probe.write(groups, regions);
        }
    }
    if (test) {
        puts("All storage reads and transfers matched CPU bytes");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
