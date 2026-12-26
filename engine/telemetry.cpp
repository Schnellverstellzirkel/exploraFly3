#include "telemetry.hpp"
#include "frames.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>

namespace fly {
namespace {
// The two searches share an array. Test all three quartile boundaries at
// once to shorten both dependent load chains, then shift only between ranks.
void replace(float *values, float expired, float sample) {
    if (sample == expired) {
        return;
    }
    static_assert(std::has_single_bit(Telemetry::window) && std::numeric_limits<float>::is_iec559);
    // Positive finite IEEE floats sort in unsigned bit order.
    auto key = [](float x) { return std::bit_cast<uint32_t>(x); };
    uint32_t from = 0, to = 0;
    for (uint32_t step = Telemetry::window / 4; step; step /= 4) {
        auto quarter = [&](uint32_t start, uint32_t target) {
            const float *p = values + start;
            return (key(p[step - 1]) < target) + (key(p[step * 2 - 1]) < target) +
                   (key(p[step * 3 - 1]) < target);
        };
        from += step * quarter(from, key(expired));
        to += step * quarter(to, key(sample));
    }
    if constexpr (std::countr_zero(Telemetry::window) % 2) {
        from += key(values[from]) < key(expired);
        to += key(values[to]) < key(sample);
    }
    // Only the incoming key can be past the end. The expired one exists.
    to += key(values[to]) < key(sample);
    if (to > from) {
        --to;
        std::memmove(values + from, values + from + 1, (to - from) * sizeof(float));
    } else {
        std::memmove(values + to + 1, values + to, (from - to) * sizeof(float));
    }
    values[to] = sample;
}

void add(StageStats &stage, double ms, double budget) {
    auto &limits = StageStats::limits;
    auto bin =
        std::lower_bound(limits.begin(), limits.end(), ms,
                         [budget](double ratio, double value) { return ratio * budget < value; });
    ++stage.bins[bin - limits.begin()];
    ++stage.samples;
    stage.sum += ms;
    stage.peak = std::max(stage.peak, ms);
}
} // namespace

Telemetry::Telemetry(double budgetMs)
    : limit(budgetMs > 0. && std::isfinite(budgetMs) ? budgetMs : defaultBudget) {
}

// TwoSum preserves small intervals through the arrival and expiry of a long pause.
void Telemetry::Sum::add(double ms) {
    double next = high + ms;
    double part = next - high;
    low += (high - (next - part)) + (ms - part);
    high = next;
}

void Telemetry::reset() {
    head = count = used = over = 0;
    sum = shortSum = {};
    total = StageStats{"GPU"};
    dropped = 0;
}

void Telemetry::push(double wallMs, const Times *completed) {
    if (completed && completed->count) {
        record(*completed);
    }
    if (!(wallMs >= std::numeric_limits<float>::denorm_min() &&
          wallMs <= std::numeric_limits<float>::max())) {
        return;
    }
    float sample = float(wallMs);
    if (count < window) {
        auto end = sorted.begin() + count;
        auto position = std::lower_bound(sorted.begin(), end, sample);
        std::move_backward(position, end, end + 1);
        *position = sample;
    } else {
        replace(sorted.data(), times[head], sample);
        sum.add(-times[head]);
        over -= missed[head];
    }
    // A monitor's exact period can round up when stored as a float.
    missed[head] = wallMs > limit;
    over += wallMs > limit;
    if (count >= recent) {
        shortSum.add(-times[(head + window - recent) % window]);
    }
    shortSum.add(sample);
    sum.add(sample);
    times[head] = sample;
    // Mirror just enough of the prefix to give the HUD a contiguous span.
    if (head < graph - 1) {
        times[window + head] = sample;
    }
    head = (head + 1) % window;
    count = std::min(count + 1, window);
}

double Telemetry::fps() const {
    return shortSum.value() > 0. ? 1000. * std::min(count, recent) / shortSum.value() : 0.;
}

std::span<const float> Telemetry::history() const {
    uint32_t n = std::min(count, graph);
    return {times.data() + (head < n ? head + window : head) - n, n};
}

FrameStats Telemetry::stats() const {
    if (!count) {
        return {};
    }
    auto first = sorted.begin(), end = first + count;
    double median = (double(first[(count - 1) / 2]) + first[count / 2]) * .5;
    auto spikes = uint32_t(end - std::upper_bound(first, end, 2. * median));
    // Nearest ranks, one-based ceil(p*n). Both tails include the maximum
    // until at least 100 and 1000 samples respectively have arrived.
    return {sum.value() / count,
            median,
            sorted[count - count / 100 - 1],
            sorted[count - count / 1000 - 1],
            sorted[count - 1],
            count,
            over,
            spikes};
}

void Telemetry::record(const Times &report) {
    static_assert(maxMarks <= labels);
    if (report.count > maxMarks) {
        dropped += report.count;
        return;
    }
    if (report.total >= 0. && std::isfinite(report.total)) {
        add(total, report.total, limit);
    }
    for (uint32_t i = 0; i < report.count; ++i) {
        auto name = report.names[i];
        auto ms = report.ms[i];
        if (!name || !*name || ms < 0. || !std::isfinite(ms)) {
            ++dropped;
            continue;
        }
        // A conditional shadow update shifts all subsequent marks. Cache
        // both common labels at a position, checking their contents on use.
        auto match = [&](uint32_t j) { return j < used && !std::strcmp(passes[j].name, name); };
        uint32_t id = last[i];
        if (!match(id)) {
            id = alternate[i];
            if (!match(id)) {
                id = 0;
                while (id < used && std::strcmp(passes[id].name, name)) {
                    ++id;
                }
            }
            if (id == used) {
                size_t length = std::strlen(name);
                if (id == labels || length >= sizeof(StageStats::name)) {
                    ++dropped;
                    continue;
                }
                passes[id] = {};
                std::memcpy(passes[id].name, name, length + 1);
                ++used;
            }
            alternate[i] = last[i];
            last[i] = uint8_t(id);
        }
        add(passes[id], ms, limit);
    }
}
} // namespace fly
