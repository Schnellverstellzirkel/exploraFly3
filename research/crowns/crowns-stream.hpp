#pragma once
#include "crowns.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <exception>
#include <memory>
#include <thread>

namespace fly::crown_stream {
// The caller owns all inputs. Keep them immutable until the queue is destroyed.
struct Source {
    const Terrain &field;
    const Survey &survey;
    std::span<const uint32_t> lanes;
    std::span<const Crown> measured;
};

struct Request {
    uint32_t page;
    Region region;
    bool operator==(const Request &) const = default;
};

struct Result {
    Request key;
    uint32_t epoch;
    CrownRange range;
    std::exception_ptr failure;
    alignas(64) std::array<PackedCrown, crownCapacity> packed;
};

// One foreground thread submits consecutive jobs and consumes complete
// pages. One background thread generates immutable entries and sleeps when
// idle or full. Vulkan and its frame fences belong to the foreground thread.
template <unsigned jobs = 16384, unsigned slots = 128> class Prefetch {
    static_assert(std::has_single_bit(jobs) && std::has_single_bit(slots));

    struct Job {
        Request key;
        uint32_t epoch;
    };

    struct Queues {
        std::array<Job, jobs> requests;
        std::array<Result, slots> results;
    };

    Source source;
    std::unique_ptr<Queues> ring;
    // Separate producer and consumer counters. Unsigned subtraction is
    // unambiguous because at most the ring capacity can be outstanding.
    alignas(64) std::atomic<uint32_t> offered{}, retired{}, epoch{}, change{};
    std::atomic<bool> closing{};
    unsigned pending{};
    alignas(64) std::atomic<uint32_t> taken{}, ready{};
    std::thread worker;

    void notify() {
        change.fetch_add(1, std::memory_order_release);
        change.notify_one();
    }

    void work() noexcept {
        uint32_t in = 0, out = 0;
        for (;;) {
            // Observe the wake-up counter before checking work and stop.
            auto ticket = change.load(std::memory_order_acquire);
            if (closing.load(std::memory_order_acquire)) {
                return;
            }
            if (in == offered.load(std::memory_order_acquire)) {
                change.wait(ticket, std::memory_order_acquire);
                continue;
            }
            auto job = ring->requests[in & (jobs - 1)];
            if (job.epoch != epoch.load(std::memory_order_acquire)) {
                taken.store(++in, std::memory_order_release);
                continue;
            }
            if (out - retired.load(std::memory_order_acquire) == slots) {
                change.wait(ticket, std::memory_order_acquire);
                continue;
            }
            taken.store(++in, std::memory_order_release);
            auto &result = ring->results[out & (slots - 1)];
            result.key = job.key;
            result.epoch = job.epoch;
            result.failure = nullptr;
            try {
                result.range =
                    fillCrownPage(result.packed, source.field, source.survey, job.key.region,
                                  job.key.page, source.lanes, source.measured);
            } catch (...) {
                result.failure = std::current_exception();
            }
            ready.store(++out, std::memory_order_release);
            ready.notify_one();
        }
    }

    void advance() {
        retired.store(retired.load(std::memory_order_relaxed) + 1, std::memory_order_release);
        notify();
    }

  public:
    static constexpr size_t bytes = sizeof(Queues);

    explicit Prefetch(Source data) : source(data), ring(std::make_unique_for_overwrite<Queues>()) {
        warmCrowns();
        worker = std::thread([this] { work(); });
    }

    ~Prefetch() {
        closing.store(true, std::memory_order_release);
        notify();
        worker.join();
    }

    Prefetch(const Prefetch &) = delete;
    Prefetch &operator=(const Prefetch &) = delete;

    // Enqueue a prefix without blocking. Retry any remainder on a later frame.
    size_t enqueue(std::span<const Request> list) {
        auto n = offered.load(std::memory_order_relaxed);
        auto available = jobs - (n - taken.load(std::memory_order_acquire));
        auto count = std::min<size_t>(list.size(), available);
        if (!count) {
            return 0;
        }
        auto tag = epoch.load(std::memory_order_relaxed);
        for (auto k : list.first(count)) {
            ring->requests[n & (jobs - 1)] = {k, tag};
            ++n;
        }
        pending += unsigned(count);
        offered.store(n, std::memory_order_release);
        notify();
        return count;
    }

    // Drop earlier requests on a teleport. An active generate may finish,
    // but no result from the old region can escape through front().
    void cancel() {
        pending = 0;
        epoch.fetch_add(1, std::memory_order_release);
        notify();
    }

    // Only the startup and benchmark paths use wait=true. A valid returned
    // view is immutable until release() or cancellation on the same thread.
    const Result *front(bool wait = false) {
        if (!pending) {
            return nullptr;
        }
        for (;;) {
            auto n = retired.load(std::memory_order_relaxed);
            if (n == ready.load(std::memory_order_acquire)) {
                if (!wait) {
                    return nullptr;
                }
                ready.wait(n, std::memory_order_acquire);
                continue;
            }
            const auto &result = ring->results[n & (slots - 1)];
            if (result.epoch != epoch.load(std::memory_order_relaxed)) {
                advance();
                continue;
            }
            if (result.failure) {
                std::rethrow_exception(result.failure);
            }
            return &result;
        }
    }

    unsigned outstanding() const { return pending; }

    // Call once for each result accepted from front(), before polling again.
    void release() {
        --pending;
        advance();
    }
};
} // namespace fly::crown_stream
