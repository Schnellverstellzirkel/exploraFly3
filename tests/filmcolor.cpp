#include "filmgpu.hpp"
#include "frames.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <stdexcept>
#include <vector>

using namespace fly;

namespace {
double sinc(double x) {
    double a = std::numbers::pi * x;
    return a ? std::sin(a) / a : 1.;
}

template <int n> auto taps() {
    std::array<double, n> filter;
    double sum = 0;
    for (int i = 0; i < n; ++i) {
        double x = (i - (n - 1) * .5) * .5;
        sum += filter[i] = sinc(x) * sinc(.5 * x);
    }
    for (auto &t : filter) {
        t /= sum;
    }
    return filter;
}

void reference(VkExtent2D extent, const uint8_t *rgba, const uint8_t *encoded) {
    int w = int(extent.width), h = int(extent.height);
    const auto hx = taps<7>();
    const auto hy = taps<8>();
    unsigned mismatches = 0;
    int peak = 0;
    auto compare = [&](int i, double value) {
        int error = abs(int(encoded[i]) - int(std::lround(value)));
        mismatches += error != 0;
        peak = std::max(peak, error);
    };
    auto rgb = [&](int x, int y) {
        int k = 4 * (std::clamp(x, 0, w - 1) + w * std::clamp(y, 0, h - 1));
        double r = rgba[k] / 255., g = rgba[k + 1] / 255., b = rgba[k + 2] / 255.;
        double luma = .2126 * r + .7152 * g + .0722 * b;
        return std::array{luma, (b - luma) / 1.8556, (r - luma) / 1.5748};
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            compare(y * w + x, 16. + 219. * rgb(x, y)[0]);
            if ((x | y) & 1) {
                continue;
            }
            double cb = 0, cr = 0;
            for (int dy = 0; dy < 8; ++dy) {
                for (int dx = 0; dx < 7; ++dx) {
                    auto pixel = rgb(x + dx - 3, y + dy - 3);
                    cb += hx[dx] * hy[dy] * pixel[1];
                    cr += hx[dx] * hy[dy] * pixel[2];
                }
            }
            int offset = w * (h + y / 2) + x;
            compare(offset, std::clamp(128. + 224. * cb, 16., 240.));
            compare(offset + 1, std::clamp(128. + 224. * cr, 16., 240.));
        }
    }
    auto count = 3 * w * h / 2;
    printf("%dx%d NV12 · %u of %d differ, max %d code values vs direct double reference\n", w, h,
           mismatches, count, peak);
    if (peak > 1 || mismatches > unsigned(count) / 1000 + 1) {
        throw std::runtime_error("NV12 conversion mismatch");
    }
}

void exercise(const Gpu &gpu, VkExtent2D size, unsigned loops) {
    auto bytes = 4ull * size.width * size.height;
    Image source;
    source.create(gpu, size, VK_FORMAT_R8G8B8A8_UNORM,
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                      VK_IMAGE_USAGE_STORAGE_BIT);
    FilmNV12 nv12;
    nv12.create(gpu, source);
    Buffer input, rgba;
    input.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true);
    rgba.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto pixels = static_cast<uint8_t *>(input.ptr);
    uint32_t state = 42;
    for (size_t i = 0; i < bytes; ++i) {
        state = state * 1664525u + 1013904223u;
        // Saturated colour bars followed by high-frequency noise.
        pixels[i] = i < bytes / 3 ? 255 * ((i / 64 >> (i % 4)) & 1) : uint8_t(state >> 24);
    }
    auto cmd = gpu.begin();
    source.transition(cmd, copyTo);
    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {size.width, size.height, 1};
    vkCmdCopyBufferToImage(cmd, input.handle, source.handle, copyTo.layout, 1, &copy);
    gpu.finish(cmd);

    Frame frame;
    frame.create(gpu, 0);
    std::vector<double> raw, packed;
    for (unsigned i = 0; i < loops; ++i) {
        cmd = frame.begin();
        source.readback(cmd, rgba);
        frame.mark("RGBA readback");
        unsigned slot = i % framesInFlight;
        nv12.record(cmd, slot);
        frame.mark("NV12 conversion & readback");
        frame.submit();
        frame.wait();
        if (i < framesInFlight && size.width < 1000) {
            reference(size, static_cast<const uint8_t *>(rgba.ptr), nv12.pixels(slot));
        }
        if (i >= 8 && frame.report.count == 2) {
            raw.push_back(frame.report.ms[0]);
            packed.push_back(frame.report.ms[1]);
        }
    }
    if (!raw.empty()) {
        auto summarize = [&](const char *name, std::vector<double> &values) {
            std::sort(values.begin(), values.end());
            auto q = [&](double p) { return values[size_t(p * (values.size() - 1))]; };
            printf("%s %ux%u %zu samples · GPU p50/p95/p99/max %.3f/%.3f/%.3f/%.3f ms\n", name,
                   size.width, size.height, values.size(), q(.5), q(.95), q(.99), q(1.));
        };
        summarize("RGBA", raw);
        summarize("NV12", packed);
    }
}
} // namespace

int main() try {
    Gpu gpu;
    gpu.open();
    exercise(gpu, {32, 18}, 2);
    exercise(gpu, {132, 34}, 2);
    exercise(gpu, {640, 360}, 2);
    exercise(gpu, {1920, 1080}, 88);
} catch (const std::exception &error) {

    fprintf(stderr, "%s\n", error.what());
    return 1;
}
