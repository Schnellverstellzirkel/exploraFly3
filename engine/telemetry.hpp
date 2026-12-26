#pragma once
#include <array>
#include <bitset>
#include <cstdint>
#include <span>

namespace fly {
struct Times;

struct FrameStats {
    double mean{}, p50{}, p99{}, p999{}, peak{}; // ms
    uint32_t samples{}, overBudget{}, spikes{};  // spikes exceed twice the median
};

struct StageStats {
    char name[24]{};
    double sum{}, peak{}; // ms
    uint64_t samples{};
    // Inclusive upper bounds as fractions of one frame budget. Final bin is >2.
    static constexpr std::array limits{1. / 32, 1. / 16, 1. / 8, .25, .5, 1., 2.};
    std::array<uint64_t, limits.size() + 1> bins{};

    double mean() const { return samples ? sum / samples : 0.; }

    uint64_t overBudget() const { return bins[6] + bins[7]; }
};

// Single render thread. All durations in milliseconds. One unscaled interval
// between successful acquisitions, including any wait. The optional report
// belongs to a prior submission in the acquired slot. Read it before begin().
class Telemetry {
  public:
    static constexpr uint32_t window = 2048, graph = 120, recent = 60;
    static constexpr double defaultBudget = 1000. / 240.;
    explicit Telemetry(double budgetMs = defaultBudget);
    void reset();
    void push(double wallMs, const Times *completed = nullptr);

    double budget() const { return limit; }

    double fps() const;                     // frames / elapsed time over the most recent 60
    std::span<const float> history() const; // oldest first, valid until push or reset
    FrameStats stats() const;               // rolling window, exact ranks on float ms

    // Optional GPU aggregates since reset, keyed by label as marks can move.
    const StageStats &gpu() const { return total; }

    std::span<const StageStats> stages() const { return {passes.data(), used}; }

    // Missing or invalid marks, labels longer than 23 bytes or past capacity.
    uint64_t droppedMarks() const { return dropped; }

  private:
    struct Sum {
        double high{}, low{};
        void add(double ms);

        double value() const { return high + low; }
    };

    double limit;
    Sum sum, shortSum;
    uint32_t head{}, count{}, over{};
    std::bitset<window> missed;
    std::array<float, window + graph - 1> times{};
    std::array<float, window> sorted{};

    static constexpr uint32_t labels = 32;
    std::array<StageStats, labels> passes{};
    std::array<uint8_t, labels> last{}, alternate{};
    StageStats total{"GPU"};
    uint32_t used{};
    uint64_t dropped{};
    void record(const Times &report);
};
} // namespace fly
