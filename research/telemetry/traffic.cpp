#include "stream.hpp"
#include <algorithm>
#include <cstdio>

// Keep the measurement hook out of both gameplay and the timed binary.
namespace {
size_t calls, bytes, largest;
}

extern "C" void *__real_memmove(void *, const void *, size_t);

extern "C" void *__wrap_memmove(void *dst, const void *src, size_t count) {
    ++calls;
    bytes += count;
    largest = std::max(largest, count);
    return __real_memmove(dst, src, count);
}

int main() {
    trace_test::Samples input;
    trace_test::fill(input);
    fly::Telemetry perf;
    for (uint32_t i = 0; i < perf.window; ++i) {
        perf.push(input[i]);
    }
    calls = bytes = largest = 0;
    for (uint32_t i = perf.window; i < input.size(); ++i) {
        perf.push(input[i]);
    }
    auto frames = input.size() - perf.window;
    std::printf("%zu frames, %zu memmoves, %.1f bytes/frame, %zu bytes max\n", frames, calls,
                double(bytes) / frames, largest);
    return calls == 0 || calls > frames || largest > sizeof(float) * (perf.window - 1);
}
