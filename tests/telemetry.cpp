#include "telemetry.hpp"
#include "frames.hpp"
#include "stage_times.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <numeric>
#include <random>

namespace {
using namespace fly;

void check(bool valid, const char *what) {
    if (!valid) {
        std::fprintf(stderr, "telemetry failure: %s\n", what);
        std::abort();
    }
}

void verifyWindow(const Telemetry &perf, std::span<const double> source) {
    auto active = source.last(std::min<size_t>(source.size(), Telemetry::window));
    auto n = active.size();
    auto stats = perf.stats();
    check(stats.samples == n, "count");
    std::array<float, Telemetry::window> values{};
    std::copy(active.begin(), active.end(), values.begin());
    auto h = perf.history();
    check(h.size() == std::min<size_t>(n, Telemetry::graph), "graph length");
    check(std::equal(h.begin(), h.end(), values.data() + n - h.size()), "graph order");
    auto recent = std::min<size_t>(n, Telemetry::recent);
    auto end = values.data() + n;
    double ms = std::accumulate(end - recent, end, 0.);
    check(std::abs(perf.fps() - 1000. * recent / ms) < 1e-8, "recent throughput");
    check(std::abs(stats.mean - std::accumulate(values.data(), end, 0.) / n) < 1e-10, "mean");
    std::sort(values.data(), end);
    double median = (double(values[(n - 1) / 2]) + values[n / 2]) * .5;
    auto tail = [&](size_t perMille) { return values[(n * perMille + 999) / 1000 - 1]; };
    check(stats.p50 == median, "p50");
    check(stats.p99 == tail(990), "p99");
    check(stats.p999 == tail(999), "p99.9");
    check(stats.peak == values[n - 1], "peak");
    auto slow = [&](double wall) { return wall > perf.budget(); };
    auto spike = [median](float wall) { return wall > median * 2.; };
    check(stats.overBudget == std::count_if(active.begin(), active.end(), slow), "budget");
    check(stats.spikes == std::count_if(values.data(), end, spike), "spikes");
}

void checkWall() {
    constexpr double target = 1000. / 144.;
    Telemetry perf(target);
    check(perf.history().empty() && perf.fps() == 0. && perf.stats().samples == 0, "empty");
    for (double invalid : {0., -1., std::numeric_limits<double>::quiet_NaN(),
                           std::numeric_limits<double>::infinity(), 1.e90}) {
        perf.push(invalid);
    }
    check(perf.history().empty(), "non-finite and out-of-range time");
    for (int i = 0; i < 2; ++i) {
        perf.push(i ? std::nextafter(target, 100.) : target);
        check(perf.stats().overBudget == uint32_t(i), "budget boundary before float cast");
    }
    perf.reset();
    std::array<double, 8 * Telemetry::window> samples{};
    std::mt19937 rng(0x24a4);
    for (size_t i = 0; i < samples.size(); ++i) {
        size_t k = i % Telemetry::window;
        switch (i / Telemetry::window) {
        case 0:
        case 1:
            samples[i] = (k % 17) ? target : 2. * target;
            break;
        case 2:
            samples[i] = 1. + k;
            break;
        case 3:
            samples[i] = Telemetry::window - k;
            break;
        case 4:
            samples[i] = k % 2 == 0 ? 1.e-6 : 3000.;
            break;
        default:
            samples[i] = double(1 + rng() % 100000) * .0001 * (i % 181 == 0 ? 50 : 1);
        }
        perf.push(samples[i]);
        if (k < 3 || (i % 41) == 0 || k + 1 == Telemetry::window || k == 98 || k == 99 ||
            k == 998 || k == 999 || k == Telemetry::graph - 1 || k == Telemetry::graph) {
            verifyWindow(perf, std::span(samples).first(i + 1));
        }
    }
    perf.reset();
    check(perf.history().empty() && perf.fps() == 0. && perf.budget() == target, "reset");
    perf.push(17.);
    verifyWindow(perf, std::array{17.});
    perf.push(0x1p80);
    for (uint32_t i = 1; i <= Telemetry::window; ++i) {
        perf.push(2.);
        if (i == Telemetry::recent) {
            check(perf.fps() == 500., "rate after extreme outlier leaves recent window");
        }
    }
    check(perf.stats().mean == 2., "mean after extreme outlier leaves full window");
    check(Telemetry(-1.).budget() == Telemetry::defaultBudget, "invalid target");
}

void checkReports() {
    Telemetry perf(8.);
    Times report{};
    report.total = 1.;
    perf.push(0., &report);
    check(!perf.gpu().samples && perf.stages().empty(), "timing disabled");
    report.count = 1;
    char name[] = "sky";
    report.names[0] = name;
    for (double time : {0., .25, .5, 1., 2., 4., 8., 16., 16.001}) {
        report.ms[0] = report.total = time;
        perf.push(0., &report);
    }
    check(perf.history().empty() && perf.gpu().samples == 9, "independent samples");
    auto bins = std::array<uint64_t, 8>{2, 1, 1, 1, 1, 1, 1, 1};
    check(perf.gpu().bins == bins && perf.stages()[0].bins == bins, "inclusive bin edges");
    check(perf.gpu().overBudget() == 2 && perf.gpu().peak == 16.001, "GPU spikes");
    std::strcpy(name, "sea");
    report.count = 2;
    report.names[1] = "sky";
    report.ms[1] = 1.;
    report.ms[0] = 2.;
    report.total = 3.;
    perf.push(1., &report);
    check(perf.stages().size() == 2 && perf.stages()[0].samples == 10 &&
              perf.stages()[1].mean() == 2. && std::strcmp(perf.stages()[0].name, "sky") == 0,
          "reorder and mutable source labels");
    for (unsigned i = 0; i < 128; ++i) {
        std::swap(report.names[0], report.names[1]);
        perf.push(0., &report);
    }
    check(perf.stages().size() == 2 && perf.stages()[0].samples == 138 &&
              perf.stages()[1].samples == 129 && perf.stages()[1].sum == 194.,
          "alternating orders");
    perf.reset();
    check(perf.stages().empty() && !perf.gpu().samples && !perf.gpu().peak, "reset GPU");
    report.count = 4;
    report.names[0] = nullptr;
    report.names[1] = "";
    report.names[2] = "invalid";
    report.ms[2] = std::numeric_limits<double>::quiet_NaN();
    report.names[3] = "twenty four bytes or longer";
    perf.push(1., &report);
    check(perf.stages().empty() && perf.droppedMarks() == 4, "bad stages");
    report.count = maxMarks + 1;
    perf.push(1., &report);
    check(perf.droppedMarks() == 4 + maxMarks + 1, "bad count");
    perf.reset();
    report.count = 1;
    char label[8]{};
    report.names[0] = label;
    for (int i = 0; i < 33; ++i) {
        std::snprintf(label, sizeof label, "pass-%d", i);
        perf.push(1., &report);
    }
    check(perf.stages().size() == 32 && perf.droppedMarks() == 1, "fixed label capacity");
}

void checkStageTimes() {
    char forest[] = "forest";
    std::array frames{
        Times{3, {"mist", "waves", "forest", "stale"}, {1., 2., 3., 99.}, 6.},
        Times{5, {"grove", "mist", forest, "waves", "forest"}, {4., 5., 6., 7., 8.}, 30.},
        Times{2, {"waves", "mist", "forest"}, {9., 10., 99.}, 19.},
    };
    auto names = benchmark::stageNames(frames);
    check(names == std::vector<std::string_view>{"mist", "waves", "forest", "grove"},
          "all stage names in encounter order");
    check(benchmark::stageMs(frames[0], "grove") == 0. &&
              benchmark::stageMs(frames[1], "forest") == 14. &&
              benchmark::stageMs(frames[1], "waves") == 7. &&
              benchmark::stageMs(frames[2], "forest") == 0.,
          "per-frame sums despite skipped, repeated and shifted marks");
    auto rejected = [&] {
        try {
            benchmark::stageNames(frames);
            return false;
        } catch (const std::runtime_error &) {
            return true;
        }
    };
    frames[1].count = 0;
    check(rejected(), "missing timing report");
    frames[1].count = maxMarks + 1;
    check(rejected(), "invalid timing report length");
    frames[1].count = 1;
    frames[1].names[0] = nullptr;
    check(rejected(), "missing timing label");
}
} // namespace

int main() {
    checkWall();
    checkReports();
    checkStageTimes();
    std::printf("Telemetry OK, %zu bytes, window %u, graph %u\n", sizeof(Telemetry),
                Telemetry::window, Telemetry::graph);
}
