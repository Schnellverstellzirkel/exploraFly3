#pragma once
#include "telemetry.hpp"
#include <array>
#include <random>

namespace trace_test {
inline constexpr uint32_t batch = 64, batches = 129;
using Samples = std::array<double, fly::Telemetry::window + batch * batches>;

inline void fill(Samples &input) {
    std::mt19937 rng(4711);
    std::lognormal_distribution<double> time(.63, .42);
    for (size_t i = 0; i < input.size(); ++i) {
        input[i] = i % 499 == 0 ? 22. : (i % 7 == 0 ? 2. : time(rng));
    }
}
} // namespace trace_test
