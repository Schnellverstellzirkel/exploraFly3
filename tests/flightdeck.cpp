#include "flightdecklayout.hpp"
#include "flight.hpp"
#include "png.hpp"
#include "telemetry.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

using namespace fly;

namespace {
using Clock = std::chrono::steady_clock;

struct Pixel {
    uint8_t c[4];
};

struct Coverage {
    double guide{}, marker{};
};

Coverage diagram(const deck::Packet &data, uint32_t shape, uint32_t u, uint32_t v) {
    auto clip = [](double t) { return std::clamp(t, 0., 1.); };
    if (shape == deck::graph) {
        unsigned i = unsigned((u + .5) * 120. / data.graphWidth);
        auto level = double(data.samples[i / 4] >> (8 * (i % 4)) & 255);
        double h = data.graphHeight, y = h - v - .5;
        double d = y - h * level / 255.;
        double edge = clip(1.5 - std::abs(d));
        return {.55 * clip(1. - std::abs(y - h * .5)),
                level > 0. ? std::max(.13 * clip(.5 - d), edge) : 0.};
    }
    if (shape == deck::stick) {
        auto w = data.stickWidth, h = data.stickHeight;
        double r = .34 * std::min(w, h), dot = std::max(1.4, .15 * r);
        double x = u + .5 - .5 * w, y = v + .5 - .4 * h, t = v + .5 - .9 * h;
        double radius = std::abs(std::hypot(x, y) - r);
        double horizontal = std::max(std::abs(x) - r, std::abs(y));
        double vertical = std::max(std::abs(y) - r, std::abs(x));
        double rail = std::max(std::abs(x) - r, std::abs(t));
        double notch = std::max(std::abs(t) - .12 * r, std::abs(x));
        double knob = std::hypot(x - data.roll * (r - dot), y - data.pitch * (r - dot)) - dot;
        double pedal = std::max(std::abs(x - data.yaw * r) - dot, std::abs(t) - .68 * dot);
        return {clip(1.1 - std::min({radius, horizontal, vertical, rail, notch})),
                clip(.5 - std::min(knob, pedal))};
    }
    return {};
}

void verify(const Pixel *data, VkExtent2D size, const FlightdeckData &input) {
    deck::Packet out{};
    deck::Type type;
    auto atlas = type.rasterize();
    auto n = deck::layout(out, type, size, input);
    std::vector<uint8_t> checked(size.width * size.height);
    auto src = [&](uint32_t x, uint32_t y, int c) {
        if (y < 32) {
            return 255;
        }
        int level = int(x * 255 / (size.width - 1));
        return c == 0 ? level : c == 1 ? 255 - level : int(y * 255 / (size.height - 1));
    };
    double low = 100, high = 0;
    for (uint32_t i = 0; i < n; ++i) {
        auto [xy, wh, uv, paint] = out.pieces[i];
        uint32_t x = xy & 65535, y = xy >> 16, w = wh & 65535, h = wh >> 16, u = uv & 65535,
                 v = uv >> 16, shape = paint >> 24;
        assert(x + w <= size.width && y + h <= size.height);
        if (shape == deck::text) {
            double luma =
                ((paint & 255) * .2126 + (paint >> 8 & 255) * .7152 + (paint >> 16 & 255) * .0722) /
                255.;
            low = std::min(low, (luma + .05) /
                                    (.052 + .0017 * .2126 + .0053 * .7152 + .009 * .0722 + .05));
        }
        for (uint32_t j = 0; j < h; ++j) {
            for (uint32_t k = 0; k < w; ++k) {
                uint32_t at = (y + j) * size.width + x + k;
                assert(checked[at] == 0);
                checked[at] = 1;
                assert(data[at].c[3] == 255);
                auto coverage2 = diagram(out, shape, u + k, v + j);
                for (int c = 0; c < 3; c++) {
                    double code = src(x + k, y + j, c) / 255.;
                    double scene =
                        code <= .04045 ? code / 12.92 : std::pow((code + .055) / 1.055, 2.4);
                    double paper = .052 * scene + (c == 0 ? .0017 : c == 1 ? .0053 : .009);
                    double coverage = shape == deck::solid ? 1.
                                      : shape == deck::text
                                          ? atlas[(v + j) * deck::Type::pitch + u + k] / 255.
                                          : 0.;
                    double tint = double((paint >> (8 * c)) & 255) / 255.;
                    double linear = std::lerp(paper, tint, coverage);
                    constexpr int guide[]{70, 96, 109}, accent[]{60, 211, 170};
                    linear = std::lerp(linear, guide[c] / 255., coverage2.guide);
                    linear = std::lerp(linear, accent[c] / 255., coverage2.marker);
                    double result = linear <= .0031308 ? linear * 12.92
                                                       : 1.055 * std::pow(linear, 1. / 2.4) - .055;
                    double diff = std::abs(std::round(result * 255) - data[at].c[c]);
                    high = std::max(high, diff);
                }
            }
        }
    }
    assert(high <= 1.);
    assert(low >= 4.5);
    int unchanged = 0;
    for (uint32_t y = 0; y < size.height; ++y) {
        for (uint32_t x = 0; x < size.width; ++x) {
            auto at = y * size.width + x;
            if (!checked[at]) {
                assert(data[at].c[3] == 255);
                for (int c = 0; c < 3; ++c) {
                    assert(data[at].c[c] == src(x, y, c));
                }
                ++unchanged;
            }
        }
    }
    printf("Verified %u pieces, %d untouched pixels, max error %.0f/255", n, unchanged, high);
    if (n) {
        printf(", text contrast >=%.2f", low);
    }
    puts("");
}

void report(int mode, std::vector<double> &gpu, std::vector<double> &cpu) {
    auto show = [](std::vector<double> &data) {
        std::sort(data.begin(), data.end());
        for (double p : {.5, .95, .99}) {
            printf(" %.2f", data[size_t(p * data.size())]);
        }
    };
    printf("mode %d, %zu frames. p50 p95 p99 in us. GPU", mode, gpu.size());
    show(gpu);
    printf("  CPU");
    show(cpu);
    puts("");
}
} // namespace

int main(int argc, char **argv) try {
    uint32_t w = argc > 1 ? std::stoul(argv[1]) : 1281;
    uint32_t h = argc > 2 ? std::stoul(argv[2]) : 721;
    int rounds = argc > 3 ? std::stoi(argv[3]) : 0;
    if (w < 128 || h < 72 || w > 8192 || h > 8192 || rounds < 0) {
        return 1;
    }
    VkExtent2D size{w, h};
    Gpu gpu;
    if (std::getenv("FLIGHTDECK_TEST_BGRA")) {
        Gpu probe;
        probe.open();
        VkPhysicalDeviceFeatures caps{};
        vkGetPhysicalDeviceFeatures(probe.physical, &caps);
        if (!caps.shaderStorageImageReadWithoutFormat ||
            !caps.shaderStorageImageWriteWithoutFormat) {
            throw std::runtime_error("Requested native formatless test is unsupported");
        }
        gpu.nativeBgra = true;
    }
    gpu.open();
    Image fallback, direct;
    Buffer copy;
    for (auto *target : {&fallback, &direct}) {
        auto format = target == &direct && gpu.nativeBgra ? VK_FORMAT_B8G8R8A8_UNORM
                                                          : VK_FORMAT_R8G8B8A8_UNORM;
        target->create(gpu, size, format,
                       VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    }
    Pass backdrop;
    backdrop.compute(gpu,
                     gpu.nativeBgra ? "flightdeckbackdrop.native.comp" : "flightdeckbackdrop.comp",
                     {output(fallback)});
    copy.create(gpu, 4ull * w * h, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto t = Clock::now();
    Flightdeck deck;
    deck.create(gpu, fallback);
    printf("Flightdeck creation %.3f ms at %ux%u\n",
           std::chrono::duration<double, std::milli>(Clock::now() - t).count(), w, h);
    Airframe aircraft;
    aircraft.speed = 126.37;
    aircraft.location.z = 776.8;
    aircraft.pose = attitude(rad(20.5), rad(1.22), rad(-25.68));
    aircraft.power = .835;
    aircraft.actuators = {.pitch = .45, .roll = -.33, .yaw = .63};
    Telemetry timing;
    for (int i = 0; i < 330; ++i) {
        timing.push(4.78 + .23 * std::sin(.4 * i) + .1 * std::cos(.07 * i) +
                    (i % 54 == 4 ? 2.36 : 0.));
    }
    Frames frames;
    frames.create(gpu);
    std::vector<Pixel> previous(size_t(w) * h);
    std::vector<double> cpuTicks, gpuTicks;
    FlightdeckData settings;
    auto paint = [&](Frame &frame, bool native, bool readback) {
        auto cmd = frame.begin();
        auto &target = native ? direct : fallback;
        target.transition(cmd, storeOnly);
        frame.screen = {nullptr, native ? direct.view : VK_NULL_HANDLE, size, native};
        VkDescriptorImageInfo dst{VK_NULL_HANDLE, target.view, VK_IMAGE_LAYOUT_GENERAL};
        VkWriteDescriptorSet set{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        set.dstSet = backdrop.sets[frame.index];
        set.dstBinding = 0;
        set.descriptorCount = 1;
        set.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        set.pImageInfo = &dst;
        vkUpdateDescriptorSets(gpu.device, 1, &set, 0, nullptr);
        backdrop.bind(cmd, frame.index);
        vkCmdDispatch(cmd, (w + 7) / 8, (h + 7) / 8, 1);
        frame.mark("display");
        auto begin = Clock::now();
        bool drawn = deck.draw(frame, fallback, settings);
        auto us = std::chrono::duration<double, std::micro>(Clock::now() - begin).count();
        assert(drawn == (settings.help || settings.performance || settings.telemetry));
        frame.mark("flightdeck");
        if (readback) {
            target.readback(cmd, copy);
        }
        frame.submit();
        return us;
    };
    for (int mode : {0, 1, 2, 4, 6, 7}) {
        settings = {bool(mode & 1), bool(mode & 2), bool(mode & 4), &aircraft, 134.24, &timing};
        // Same slot after a direct display recreates the capture descriptor.
        for (int pass = 0; pass < 2; ++pass) {
            auto &frame = frames.slots[0];
            paint(frame, !pass, true);
            frame.wait();
            auto pixels = static_cast<Pixel *>(copy.ptr);
            if (!pass) {
                if (gpu.nativeBgra) {
                    for (size_t i = 0; i < previous.size(); ++i) {
                        std::swap(pixels[i].c[0], pixels[i].c[2]);
                    }
                }
                verify(pixels, size, settings);
                std::copy_n(pixels, previous.size(), previous.begin());
            } else {
                assert(!std::memcmp(pixels, previous.data(), previous.size() * sizeof(Pixel)));
                if (argc > 4) {
                    auto name = std::string(argv[4]) + "-" + std::to_string(mode) + ".png";
                    savePng(name.c_str(), size, copy);
                }
            }
        }
    }
    if (!rounds) {
        return 0;
    }
    if (!gpu.timerBits) {
        return 1;
    }
    cpuTicks.reserve(rounds);
    gpuTicks.reserve(rounds);
    for (int mode : {0, 1, 2, 4, 6, 7}) {
        settings = {bool(mode & 1), bool(mode & 2), bool(mode & 4), &aircraft, 134.24, &timing};
        cpuTicks.clear();
        gpuTicks.clear();
        for (int i = -128; i < rounds; ++i) {
            auto &frame = frames.slots[(i + 128) % framesInFlight];
            frame.wait();
            auto last = frame.report.ms[1];
            aircraft.speed += .007;
            aircraft.power = .5 + .5 * std::sin(i * .1);
            timing.push(4.2 + .8 * std::cos(.21 * i));
            auto cpu = paint(frame, (i & 2) != 0, false);
            if (i >= 0) {
                cpuTicks.push_back(cpu);
                gpuTicks.push_back(last * 1000.);
            }
        }
        frames.drain();
        report(mode, gpuTicks, cpuTicks);
    }
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 2;
}
