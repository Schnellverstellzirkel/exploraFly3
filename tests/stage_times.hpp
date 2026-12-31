#pragma once
#include "frames.hpp"
#include <algorithm>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace fly::benchmark {
// A conditional pass can change all following indices, even after warmup.
// Discover labels in encounter order and ignore stale slots beyond count.
inline std::vector<std::string_view> stageNames(std::span<const Times> frames) {
    std::vector<std::string_view> names;
    for (const auto &frame : frames) {
        if (!frame.count || frame.count > maxMarks) {
            throw std::runtime_error("Incomplete GPU timing report");
        }
        for (unsigned j = 0; j < frame.count; ++j) {
            if (!frame.names[j] || !*frame.names[j]) {
                throw std::runtime_error("Missing GPU stage label");
            }
            std::string_view name = frame.names[j];
            if (std::find(names.begin(), names.end(), name) == names.end()) {
                names.push_back(name);
            }
        }
    }
    return names;
}

// One sample per frame. Sum repeated passes and charge zero for skipped passes.
inline double stageMs(const Times &frame, std::string_view name) {
    double sum = 0.;
    for (unsigned j = 0; j < frame.count; ++j) {
        if (name == frame.names[j]) {
            sum += frame.ms[j];
        }
    }
    return sum;
}
} // namespace fly::benchmark
