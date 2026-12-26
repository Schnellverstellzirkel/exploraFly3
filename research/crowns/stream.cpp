#include "crowns-cache.hpp"
#include "lanes.hpp"
#include "survey.hpp"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string_view>

namespace {
using namespace fly;
using namespace fly::crown_stream;
using Clock = std::chrono::steady_clock;
using Ms = std::chrono::duration<double, std::milli>;
constexpr unsigned side = 320;

void check(bool valid, const char *label) {
    if (!valid) {
        throw std::runtime_error(label);
    }
}

struct Scene {
    Terrain field;
    Survey survey;
    std::vector<uint32_t> lane;
    std::vector<Crown> swath;

    Scene() {
        const char *names[] = {"assets/fjord.efh", "assets/olden.efh"};
        field.load(names, 2);
        survey.read(field);
        lane = lanes::read("assets/lanes.efl");
        swath = readCrowns();
    }

    Source input() const { return {field, survey, lane, swath}; }
};

struct Build {
    unsigned blocks = 0, stems = 0, copies = 0;
    double submit = 0, elapsed = 0, copy = 0;
};

// Reference allocator for measuring the cost of fragmented transfers.
class Stack {
    std::vector<uint16_t> next = std::vector<uint16_t>(chunks);
    uint16_t free{};

  public:
    Stack() {
        for (unsigned i = 0; i < chunks; ++i) {
            next[i] = uint16_t(i + 1);
        }
    }

    uint16_t take() {
        auto i = free;
        free = next[i];
        return i;
    }

    void drop(uint16_t i) {
        next[i] = free;
        free = i;
    }
};

// CPU model of the proposed device-local storage.
template <class Slots> struct Pool {
    Cache<2, Slots> cache;
    std::vector<CrownRange> bounds = std::vector<CrownRange>(2 * perIsland);
    std::vector<PackedCrown> packed = std::vector<PackedCrown>(capacity);
    unsigned peak = 0;

    CrownRange &at(Request key) { return bounds[key.page + perIsland * unsigned(key.region)]; }

    void stage(const Result &r, Build &stats) {
        check(cache.insert(r.key, r.range.count), "Pool exhausted or duplicate request");
        at(r.key) = r.range;
        cache.visit(r.key, [&](Run run) {
            std::memcpy(&packed[run.first], &r.packed[run.source], run.count * sizeof(PackedCrown));
            ++stats.copies;
        });
        peak = std::max(peak, cache.liveChunks());
        stats.stems += r.range.count;
        stats.blocks = cache.liveChunks();
    }

    void verify(Source source, Request key) {
        std::array<PackedCrown, crownCapacity> expected;
        auto r = fillCrownPage(expected, source.field, source.survey, key.region, key.page,
                               source.lanes, source.measured);
        auto p = at(key);
        check(cache.contains(key) && r.count == p.count && r.minZ == p.minZ && r.maxZ == p.maxZ,
              "Asynchronous page metadata");
        unsigned count = 0;
        cache.visit(key, [&](Run run) {
            check(run.source == count && run.first + run.count <= capacity &&
                      !std::memcmp(&packed[run.first], &expected[run.source],
                                   run.count * sizeof(PackedCrown)),
                  "Asynchronous page bytes");
            count += run.count;
        });
        check(count == r.count, "Mismatched page length");
    }
};

struct Offset {
    int x, y;

    int distance() const {
        int u = 128 * std::max(std::abs(x) - 1, 0), v = 128 * std::max(std::abs(y) - 1, 0);
        return u * u + v * v;
    }
};

struct Route {
    // At the two independent high-density camera locations, move each
    // observer one page north at a time. Queue nearest pages first.
    std::vector<Offset> disk, enter, leave;
    int fjord, olden;

    explicit Route(int metres, int ax, int bx) : fjord(ax), olden(bx) {
        int r = metres + 10, bound = 1 + r / 128;
        for (int j = -bound; j <= bound; j++) {
            for (int i = -bound; i <= bound; i++) {
                Offset d{i, j};
                if (d.distance() > r * r) {
                    continue;
                }
                disk.push_back(d);
                if (Offset{i, j + 1}.distance() > r * r) {
                    enter.push_back(d);
                }
                if (Offset{i, j - 1}.distance() > r * r) {
                    leave.push_back(d);
                }
            }
        }
        std::sort(disk.begin(), disk.end(),
                  [](Offset a, Offset b) { return a.distance() < b.distance(); });
    }

    void list(std::vector<Request> &out, std::span<const Offset> offsets, int y) const {
        out.clear();
        for (auto [dx, dy] : offsets) {
            out.push_back({unsigned(fjord + dx) + side * unsigned(y + dy), Region::fjord});
            out.push_back({unsigned(olden + dx) + side * unsigned(y + dy - 6), Region::olden});
        }
    }
};

template <class Slots> void schedule(Source source, bool verify) {
    Prefetch<> queue(source);
    Pool<Slots> pool;
    Route route(4512, 91, 76);
    std::vector<Request> input;
    input.reserve(route.disk.size() * 2);
    std::vector<Build> timings;
    timings.reserve(160);
    unsigned checked = 0;
    constexpr int first = 98, last = 257;
    for (int y = first; y <= last; y++) {
        pool.cache.reclaim(y % 2);
        if (y > first) {
            route.list(input, route.leave, y - 1);
            for (auto key : input) {
                check(pool.cache.retire(y % 2, key), "Missing page on departure");
            }
        }
        route.list(input, y == first ? route.disk : route.enter, y);
        Build stats;
        auto start = Clock::now();
        auto accepted = queue.enqueue(input);
        stats.submit = Ms(Clock::now() - start).count();
        check(accepted == input.size(), "Insufficient work ring");
        for (auto job : input) {
            // Blocking here measures latency until the last page becomes
            // available. During flight the foreground would just poll.
            auto page = queue.front(true);
            auto copy = Clock::now();
            check(page && page->key == job, "Wrong completion order");
            pool.stage(*page, stats);
            queue.release();
            stats.copy += Ms(Clock::now() - copy).count();
        }
        stats.elapsed = Ms(Clock::now() - start).count();
        check(!queue.front(), "Duplicate completion");
        if (verify) {
            for (auto job : input) {
                pool.verify(source, job);
            }
            checked += input.size();
        }
        if (y == first) {
            printf("Cold %.3f ms · %zu pages · %u stems · %u copies · %.3f ms foreground model\n",
                   stats.elapsed, input.size(), stats.stems, stats.copies,
                   stats.submit + stats.copy);
        } else {
            timings.push_back(stats);
        }
    }

    // Drain both simulated fence lists, then verify every last live page.
    route.list(input, route.disk, last);
    for (auto job : input) {
        if (verify) {
            pool.verify(source, job);
        }
        check(pool.cache.retire(0, job), "Missing retained page");
    }
    pool.cache.reclaim(0);
    pool.cache.reclaim(1);
    check(!pool.cache.liveChunks(), "Missing retired chunk");
    printf("%u verified, %zu steps x %zu pages, host ring %zu bytes, peak %.3f MiB resident\n",
           checked, timings.size(), route.enter.size() * 2, queue.bytes, pool.peak / 1024.);
    auto report = [&](auto field, const char *name) {
        std::vector<double> samples;
        for (auto t : timings) {
            samples.push_back(field(t));
        }
        std::sort(samples.begin(), samples.end());
        auto q = [&](double f) { return samples[size_t(f * (samples.size() - 1))]; };
        printf("%14s p50 %.4f p95 %.4f p99 %.4f max %.4f\n", name, q(.5), q(.95), q(.99), q(1));
    };
    report([](Build t) { return t.elapsed; }, "end to end ms");
    report([](Build t) { return t.submit; }, "submit ms");
    report([](Build t) { return t.submit + t.copy; }, "foreground ms");
    report([](Build t) { return t.stems / 128.; }, "upload KiB");
    report([](Build t) { return t.copies; }, "copy runs");
}

void cancellation(Source source) {
    auto measured = source.measured.front();
    uint32_t first = crownPageId(measured) + 160 * 321;
    std::array<Request, 64> old{};
    for (auto &req : old) {
        req = {first, Region::olden};
    }
    std::array<Request, 2> next = {
        {{182 * 320 + 145, Region::fjord}, {182 * 320 + 195, Region::olden}}};
    {
        Prefetch<64, 2> queue(source);
        for (unsigned n = 0; n < 128; n++) {
            auto accepted = queue.enqueue(old);
            check(accepted > 0, "Old batch");
            check(queue.front(true)->key == old[0], "Missing prior result");
            queue.cancel();
            // The producer can still be dropping jobs. Submit incrementally
            // while previous results keep both slots occupied.
            size_t i = 0;
            while (i < next.size()) {
                i += queue.enqueue(std::span{next}.subspan(i));
                if (i < next.size()) {
                    std::this_thread::yield();
                }
            }
            for (auto key : next) {
                auto p = queue.front(true);
                check(p && p->key == key, "Stale result escaped after cancellation");
                queue.release();
            }
            check(!queue.front(), "Extra result on cancellation");
        }
        check(queue.enqueue(old) == old.size(), "Exit under backpressure");
        check(queue.front(true), "Wait on exit");
    }
    {
        std::vector<Crown> overflow(crownCapacity + 1, measured);
        Prefetch<8, 1> queue({source.field, source.survey, source.lanes, overflow});
        queue.enqueue(std::span{old}.first(1));
        bool caught = false;
        try {
            queue.front(true);
        } catch (const std::length_error &) {
            caught = true;
        }
        check(caught, "Worker exception lost");
        queue.cancel();
        queue.enqueue(std::span{next}.first(1));
        check(queue.front(true)->key == next.front(), "Worker failed after cancellation");
        queue.release();
    }
    printf("128 teleport and cancellation cycles, blocked exit and exception recovery passed\n");
}
} // namespace

int main(int argc, char **argv) try {
    Scene scene;
    bool verify = argc == 1 || std::string_view(argv[1]) != "bench";
    warmCrowns();
    if (verify) {
        cancellation(scene.input());
    }
    if (argc > 2 && std::string_view(argv[2]) == "stack") {
        schedule<Stack>(scene.input(), verify);
    } else {
        schedule<OrderedSlots>(scene.input(), verify);
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
