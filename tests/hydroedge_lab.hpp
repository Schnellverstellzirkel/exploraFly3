#pragma once
#include "frames.hpp"
#include "patches.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace fly::hydroedge {
// The facet locator mirrors these bounds from the terrain prepass.
static_assert(patchCells == 16 && patchSide == 4 && rootLevel == 10 && morphStart == .75 &&
              minDensity >= 96.);

struct Crop {
    uint32_t x, y, width, height;

    bool contains(uint32_t u, uint32_t v) const { return u - x < width && v - y < height; }
};

inline Crop nativeCrop(std::string_view view) {
    if (view == "olden") {
        return {330, 374, 284, 174};
    }
    if (view == "vatn") {
        return {162, 426, 275, 165};
    }
    return {};
}

// Alternate AB and BA within every submission. Each dispatch writes the
// same target and orders the next write with an explicit barrier.
template <class Dispatch> void times(const Gpu &gpu, Dispatch dispatch) {
    Frame frame;
    frame.create(gpu, 0, true);
    std::vector<double> base, test, delta;
    for (int batch = -8; batch < 32; batch++) {
        auto cmd = frame.begin();
        for (int i = 0; i < 16; i++) {
            const bool filtered = (i ^ (i >> 1)) & 1;
            dispatch(cmd, filtered);
            frame.mark(filtered ? "area" : "point");
        }
        frame.submit();
        frame.wait();
        if (batch < 0) {
            continue;
        }
        if (frame.report.count != 16) {
            throw std::runtime_error("Need GPU timestamps");
        }
        for (int i = 0; i < 16; i += 2) {
            double b = frame.report.ms[i + ((i >> 1) & 1)];
            double v = frame.report.ms[i + 1 - ((i >> 1) & 1)];
            base.push_back(b);
            test.push_back(v);
            delta.push_back(v - b);
        }
    }
    auto report = [](const char *name, std::vector<double> &v) {
        std::sort(v.begin(), v.end());
        auto p = [&](double q) { return v[size_t(q * (v.size() - 1))]; };
        printf("%s %.6f %.6f %.6f\n", name, p(.5), p(.95), p(.99));
    };
    printf("%zu paired GPU times · p50 / p95 / p99 ms\n", base.size());
    report("point", base);
    report("area ", test);
    report("delta", delta);
}
} // namespace fly::hydroedge
