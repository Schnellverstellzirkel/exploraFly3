#include "host.hpp"
#include "sky.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string_view>

using namespace fly;

// Linker wrappers see C++ allocations made by the executable, excluding shared
// libraries. The test only counts activity on the thread submitting the frames.
static thread_local size_t allocations;
extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);

extern "C" void *__wrap__Znwm(size_t n) {
    ++allocations;
    return __real__Znwm(n);
}

extern "C" void *__wrap__Znam(size_t n) {
    ++allocations;
    return __real__Znam(n);
}

// Exercise the recreation route on hardware that supports mode changes.
// Both wrappers are confined to this test executable.
static bool forceRecreation;
static unsigned creations;
extern "C" PFN_vkVoidFunction __real_vkGetInstanceProcAddr(VkInstance, const char *);

extern "C" PFN_vkVoidFunction __wrap_vkGetInstanceProcAddr(VkInstance instance, const char *name) {
    if (forceRecreation && !std::strcmp(name, "vkGetPhysicalDeviceSurfaceCapabilities2KHR")) {
        return nullptr;
    }
    return __real_vkGetInstanceProcAddr(instance, name);
}

extern "C" VkResult __real_vkCreateSwapchainKHR(VkDevice, const VkSwapchainCreateInfoKHR *,
                                                const VkAllocationCallbacks *, VkSwapchainKHR *);

extern "C" VkResult __wrap_vkCreateSwapchainKHR(VkDevice device, const VkSwapchainCreateInfoKHR *ci,
                                                const VkAllocationCallbacks *a,
                                                VkSwapchainKHR *out) {
    ++creations;
    return __real_vkCreateSwapchainKHR(device, ci, a, out);
}

namespace {
using Clock = std::chrono::steady_clock;

double ms(Clock::time_point a, Clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

void require(bool ok, const char *why) {
    if (!ok) {
        throw std::runtime_error(why);
    }
}

// Use the engine's final compute pass on nonuniform HDR data. A clear color
// can be compressed into metadata and underestimate the cost of a full copy.
struct Display {
    static constexpr VkDeviceSize stride = 1024;
    static_assert(sizeof(SkyFrame) <= stride);
    Image hdr, final;
    Buffer uniforms;
    Pass pass;

    void create(const Gpu &gpu, VkExtent2D size) {
        size_t count = size_t(size.width) * size.height;
        std::vector<uint16_t> halfs(4 * count);
        for (size_t i = 0; i < count; ++i) {
            uint32_t v = uint32_t((i * 2543461U) ^ ((i >> 9) * 317513U));
            halfs[4 * i] = uint16_t(0x2800 + (v & 4095));
            halfs[4 * i + 1] = uint16_t(0x2300 + ((v >> 8) & 4095));
            halfs[4 * i + 2] = uint16_t(0x2500 + ((v >> 16) & 4095));
            halfs[4 * i + 3] = 0x3c00;
        }
        hdr.upload(gpu, size, VK_FORMAT_R16G16B16A16_SFLOAT, halfs.data(), 8 * count);
        final.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                     VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
        uniforms.create(gpu, stride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        std::memset(uniforms.ptr, 0, stride * framesInFlight);
        pass.compute(gpu, gpu.nativeBgra ? "print.native.comp" : "print.comp",
                     {uniform(uniforms, stride), texture(hdr, gpu.linear), output(final)});
    }

    void draw(Frame &frame, int i) {
        auto cmd = frame.begin();
        SkyFrame scene{};
        scene.ambient.w = 4.f + float(i % 256) / 64;
        std::memcpy(static_cast<char *>(uniforms.ptr) + frame.index * stride, &scene, sizeof scene);
        frame.mark("setup");
        prepareDisplay(cmd, frame.index, pass, 2, final, &frame);
        pass.bind(cmd, frame.index);
        vkCmdDispatch(cmd, (final.extent.width + 7) / 8, (final.extent.height + 7) / 8, 1);
        frame.mark("print");
    }
};

void verifyPassLimits(Gpu &gpu) {
    Display display;
    display.create(gpu, {4, 4});
    Buffer extra;
    extra.create(gpu, 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto reject = [&](uint32_t &limit, std::string_view resource) {
        uint32_t saved = limit;
        limit = 0;
        bool rejected = false;
        try {
            Pass pass;
            pass.compute(gpu, "print.comp",
                         {uniform(display.uniforms, Display::stride),
                          texture(display.hdr, gpu.linear), output(display.final), storage(extra)},
                         4);
        } catch (const std::runtime_error &error) {
            rejected = std::string_view(error.what()).find(resource) != std::string_view::npos;
        }
        limit = saved;
        require(rejected, "Missing pass limit diagnostic");
    };
    auto &caps = gpu.properties.limits;
    reject(caps.maxPerStageDescriptorSamplers, "combined image samplers");
    reject(caps.maxDescriptorSetSamplers, "combined image samplers");
    reject(caps.maxPerStageDescriptorSampledImages, "combined image samplers");
    reject(caps.maxDescriptorSetSampledImages, "combined image samplers");
    reject(caps.maxPerStageDescriptorStorageImages, "storage images");
    reject(caps.maxDescriptorSetStorageImages, "storage images");
    reject(caps.maxPerStageDescriptorStorageBuffers, "storage buffers");
    reject(caps.maxDescriptorSetStorageBuffers, "storage buffers");
    reject(caps.maxPerStageDescriptorUniformBuffers, "uniform buffers");
    reject(caps.maxDescriptorSetUniformBuffers, "uniform buffers");
    reject(caps.maxPushConstantsSize, "push constant bytes");
    printf("Display layout · eleven simulated device limits rejected\n");
}

void verifyOutput(const Gpu &gpu) {
    constexpr VkExtent2D size{257, 131};
    constexpr size_t bytes = 4 * size.width * size.height;
    Display display;
    display.create(gpu, size);
    Image target;
    auto format = gpu.nativeBgra ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
    target.create(gpu, size, format, VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_STORAGE_BIT);
    VkImageMemoryBarrier2 begin{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    begin.srcStageMask = begin.dstStageMask = storeOnly.stage;
    begin.dstAccessMask = storeOnly.access;
    begin.newLayout = storeOnly.layout;
    begin.srcQueueFamilyIndex = begin.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    begin.image = target.handle;
    begin.subresourceRange = target.range;
    Buffer reference, sample;
    for (auto *b : {&reference, &sample}) {
        b->create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    }
    Frame frame;
    frame.create(gpu, 0, false);
    // Reuse a single descriptor set to catch stale views after capture or resize.
    for (int i = 0; i < 6; ++i) {
        frame.screen = {&begin, i ? target.view : VK_NULL_HANDLE, size, false};
        if (i == 2) {
            ++frame.screen.extent.width;
        }
        if (i == 4) {
            frame.screen.view = VK_NULL_HANDLE;
        }
        display.draw(frame, 0);
        require(frame.screen.direct == bool(i & 1), "Incorrect direct output selection");
        auto &result = frame.screen.direct ? target : display.final;
        if (frame.screen.direct) {
            result.use = storeOnly;
        }
        result.readback(frame.cmd, i ? sample : reference);
        frame.submit();
        frame.wait();
        if (i) {
            if (frame.screen.direct && gpu.nativeBgra) {
                // Readback exposes storage bytes. The presentation view interprets
                // the same bytes as BGRA, so compare logical colors in RGBA order.
                auto *pixels = static_cast<uint8_t *>(sample.ptr);
                for (size_t j = 0; j < bytes; j += 4) {
                    std::swap(pixels[j], pixels[j + 2]);
                }
            }
            require(!memcmp(sample.ptr, reference.ptr, bytes), "Display pixels changed");
        }
    }
    auto data = static_cast<uint32_t *>(reference.ptr);
    require(data[0] != data[1] && (data[0] >> 24) == 255, "Expected opaque nonuniform output");
    printf("Display output · %s · direct, capture and resize agree over %zu bytes\n",
           gpu.nativeBgra ? "BGRA" : "RGBA", 5 * bytes);
}

void pump(Host &host) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        require(event.type != SDL_QUIT, "Window closed");
        host.handle(event);
    }
}

Frame *nextFrame(Host &host, bool direct, int &stalls) {
    for (int i = 0; i < 120; ++i) {
        pump(host);
        if (auto *frame = host.acquire(direct)) {
            return frame;
        }
        ++stalls;
        if (host.minimized()) {
            SDL_WaitEventTimeout(nullptr, 8);
        }
    }
    throw std::runtime_error("No swapchain images available");
}

void waitFlag(Host &host, Uint32 flag, bool enabled) {
    auto before = Clock::now();
    for (;;) {
        pump(host);
        if (bool(SDL_GetWindowFlags(host.window) & flag) == enabled) {
            return;
        }
        require(ms(before, Clock::now()) < 800, "Window manager did not acknowledge state change");
        SDL_WaitEventTimeout(nullptr, 10);
    }
}

void windowTest(Host &host) {
    verifyOutput(host.gpu);
    Display display;
    display.create(host.gpu, host.extent);
    HostDrain guard{host};
    auto fast = host.mode;
    bool x11 = std::string_view(SDL_GetCurrentVideoDriver()) == "x11";
    int stalls = 0, direct = 0, scaled = 0;
    for (int i = 0; i < 100; ++i) {
        switch (i) {
        case 12:
        case 24:
            host.setVsync(i == 12);
            break;
        case 30:
            SDL_SetWindowSize(host.window, 851, 479);
            break;
        case 40:
        case 50:
            host.setFullscreen(i == 40);
            break;
        case 60:
            if (x11) {
                SDL_MaximizeWindow(host.window);
                waitFlag(host, SDL_WINDOW_MAXIMIZED, true);
            }
            break;
        case 70:
            if (x11) {
                SDL_RestoreWindow(host.window);
                waitFlag(host, SDL_WINDOW_MAXIMIZED, false);
                SDL_MinimizeWindow(host.window);
                waitFlag(host, SDL_WINDOW_MINIMIZED, true);
                require(!host.focused() && !host.acquire(), "Minimized window accepted a frame");
                SDL_RestoreWindow(host.window);
                waitFlag(host, SDL_WINDOW_MINIMIZED, false);
                SDL_RaiseWindow(host.window);
                waitFlag(host, SDL_WINDOW_INPUT_FOCUS, true);
            }
            break;
        case 84:
            SDL_SetWindowSize(host.window, 721, 441);
            break;
        }
        bool allow = i % 7 != 3;
        auto *frame = nextFrame(host, allow, stalls);
        require(frame->index == uint32_t(i) % framesInFlight, "Frame ordering");
        bool native = host.extent.width == display.final.extent.width &&
                      host.extent.height == display.final.extent.height;
        display.draw(*frame, i);
        require(!frame->screen.direct || (allow && native), "Expected transfer fallback");
        direct += frame->screen.direct;
        scaled += !native;
        if (i == 80) {
            // Invalidate an already acquired image, including a possible suboptimal result.
            SDL_SetWindowSize(host.window, 749, 419);
        }
        host.present(display.final);
        if (i <= 24) {
            require(host.mode == (host.vsync() ? VK_PRESENT_MODE_FIFO_KHR : fast),
                    "Incorrect presentation mode");
        }
    }
    host.drain();
    require(!x11 || scaled > 0, "Resize did not change drawable extent");
    // Early exit after a successful acquisition must still be safe.
    nextFrame(host, true, stalls);
    printf("Display window · %s · 100 submitted · %d direct · %d scaled · %d retries\n",
           SDL_GetCurrentVideoDriver(), direct, scaled, stalls);
}

struct Row {
    double acquire, record, submit, wall, print, transfer, gpu;
};

void switches(Host &host, int pairs) {
    Display display;
    display.create(host.gpu, host.extent);
    HostDrain guard{host};
    auto fast = host.mode;
    std::vector<double> entry(pairs), departure(pairs);
    int retries = 0;
    auto *warm = nextFrame(host, true, retries);
    display.draw(*warm, 0);
    host.present(display.final);
    host.drain();
    auto before = allocations;
    auto start = Clock::now();
    for (int i = 0; i < 2 * pairs; ++i) {
        bool sync = i % 2 == 0;
        auto a = Clock::now();
        host.setVsync(sync);
        auto *frame = nextFrame(host, true, retries);
        auto b = Clock::now();
        display.draw(*frame, i);
        host.present(display.final);
        require(host.mode == (sync ? VK_PRESENT_MODE_FIFO_KHR : fast), "Mode change failed");
        (sync ? entry : departure)[i / 2] = ms(a, b);
    }
    host.drain();
    auto count = allocations - before;
    printf("Switching · %u swapchain creations · %zu allocations · %d retries · %.2f ms total\n",
           creations, count, retries, ms(start, Clock::now()));
    auto report = [&](const char *name, std::vector<double> &values) {
        std::sort(values.begin(), values.end());
        printf("%s through acquisition · p50 %.4f ms · p95 %.4f ms\n", name,
               values[(pairs - 1) / 2], values[size_t(.95 * (pairs - 1))]);
    };
    report("To FIFO", entry);
    report("To fast mode", departure);
    if (forceRecreation && fast != VK_PRESENT_MODE_FIFO_KHR) {
        require(creations > unsigned(2 * pairs), "Recreation control did not exercise fallback");
    }
}

void bench(Host &host, int n, int warm, int scale, std::string_view sequence) {
    VkExtent2D size{host.extent.width * uint32_t(scale) / 100,
                    host.extent.height * uint32_t(scale) / 100};
    Display display;
    display.create(host.gpu, size);
    HostDrain guard{host};
    printf("WSI %s render %ux%u display %ux%u mode=%d format=%d images=%zu fences=%d wait=%d\n",
           SDL_GetCurrentVideoDriver(), size.width, size.height, host.extent.width,
           host.extent.height, host.mode, host.format, host.imageCount(), host.gpu.presentFences,
           host.gpu.waitForPresent != nullptr);
    std::vector<Row> rows(n);
    std::vector<double> sorted(n);
    auto run = [&](bool direct, int count, bool measure) {
        std::array<Frame *, framesInFlight> slots{};
        auto collect = [](Row &r, const Times &t) {
            if (t.count >= 3) {
                r.print = t.ms[1];
                r.transfer = t.ms[2];
                r.gpu = r.print + r.transfer;
            }
        };
        int actual = 0, stalls = 0;
        auto start = Clock::now();
        auto num = allocations;
        for (int i = 0; i < count; ++i) {
            auto a = Clock::now();
            auto *frame = nextFrame(host, direct, stalls);
            auto b = Clock::now();
            slots[i % framesInFlight] = frame;
            if (measure && i >= int(framesInFlight)) {
                collect(rows[i - framesInFlight], frame->report);
            }
            display.draw(*frame, i);
            actual += frame->screen.direct;
            auto c = Clock::now();
            host.present(display.final);
            auto d = Clock::now();
            if (measure) {
                rows[i] = {ms(a, b), ms(b, c), ms(c, d), ms(a, d)};
            }
        }
        host.drain();
        if (!measure) {
            return;
        }
        double total = ms(start, Clock::now());
        auto allocs = allocations - num;
        for (int i = std::max(0, n - int(framesInFlight)); i < n; ++i) {
            collect(rows[i], slots[i % framesInFlight]->report);
        }
        printf("attempt direct=%d actual=%d/%d alloc=%zu stalls=%d total=%.3f rate=%.1f\n", direct,
               actual, count, allocs, stalls, total, count * 1000. / total);
        auto summarize = [&](const char *label, double Row::*member) {
            double sum = 0;
            for (int i = 0; i < n; ++i) {
                sum += (sorted[i] = rows[i].*member);
            }
            std::sort(sorted.begin(), sorted.end());
            auto q = [&](double p) { return sorted[size_t(p * (n - 1))]; };
            printf("%-10s %.5f %.5f %.5f %.5f %.5f\n", label, sum / n, q(.50), q(.95), q(.99),
                   q(1.));
        };
        printf("ms         mean    p50     p95     p99     max\n");
        summarize("acquire", &Row::acquire);
        summarize("record", &Row::record);
        summarize("submit", &Row::submit);
        summarize("wall", &Row::wall);
        if (slots[0]->queries) {
            summarize("print", &Row::print);
            summarize("transfer", &Row::transfer);
            summarize("GPU", &Row::gpu);
        }
    };
    for (char path : sequence) {
        run(path == '1', warm, false);
        run(path == '1', n, true);
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 1) {
        Gpu gpu;
        gpu.open();
        verifyPassLimits(gpu);
        verifyOutput(gpu);
        return 0;
    }
    using namespace std::string_view_literals;
    if (argv[1] == "--switch"sv) {
        int pairs = argc > 2 ? std::atoi(argv[2]) : 25;
        require(pairs > 0 && pairs <= 1000, "Expected --switch [pairs forceRecreation]");
        forceRecreation = argc > 3 && std::atoi(argv[3]);
        Host host;
        host.open("ExploraFly3 · presentation", 721, 441, false, false, false);
        switches(host, pairs);
        return 0;
    }
    bool test = argv[1] == "--window"sv;
    require(test || argv[1] == "--bench"sv,
            "Expected --window or --bench [n warm vsync timing scalePercent sequence]");
    int n = argc > 2 ? std::atoi(argv[2]) : 300;
    int warm = argc > 3 ? std::atoi(argv[3]) : 100;
    bool sync = argc > 4 && std::atoi(argv[4]);
    bool timing = argc <= 5 || std::atoi(argv[5]);
    int scale = argc > 6 ? std::atoi(argv[6]) : 100;
    std::string_view sequence = argc > 7 ? argv[7] : "0110";
    require(n > 0 && n <= 250000 && warm >= 0 && warm <= 10000 && scale >= 10 && scale <= 100 &&
                !sequence.empty() && sequence.find_first_not_of("01") == std::string_view::npos,
            "Invalid presentation benchmark arguments");
    Host host;
    host.open("ExploraFly3 · presentation", 721, 441, false, sync, timing);
    if (test) {
        windowTest(host);
    } else {
        bench(host, n, warm, scale, sequence);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
