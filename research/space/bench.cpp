#include "data.hpp"
#include "time.hpp"
#include <array>
#include <cstring>
#include <string>

namespace {
using namespace fixture;

enum Method { world, separate, fused, group, folded, count };

constexpr const char *names[]{"doubles", "two-pass", "fused96", "group64", "display64"};

template <Space S, bool stream, class T>
void compare(const timing::Events &events, std::mt19937_64 &rng, const Data &d, const Camera &c,
             const char *layout, size_t passes, bool mixed) {
    auto output = buffer<T>(3 * d.n);
    auto tmp = buffer<double>(3 * d.n);
    auto ref = buffer<T>(3 * d.n);
    const auto run = [&](Method m) {
        switch (m) {
        case world:
            scan<S, stream>(c, d.xyz.get(), output.get(), d.n);
            break;
        case separate: {
            const points::Point eye{c.eye.x, c.eye.y, c.eye.z};
            if constexpr (S == Space::offset) {
                points::scan::packed<stream>(d.words.get(), output.get(), d.n, eye);
            } else {
                points::scan::packed<false>(d.words.get(), tmp.get(), d.n, eye);
                scan<Space::vector, stream>(c, tmp.get(), output.get(), d.n);
            }
            break;
        }
        case fused:
            scan<S, stream>(c, d.words.get(), output.get(), d.n);
            break;
        case group:
            grouped<S, false, stream>(c, d.groups, d.payload.get(), output.get());
            break;
        case folded:
            if constexpr (std::is_same_v<T, float>) {
                grouped<S, true, stream>(c, d.groups, d.payload.get(), output.get());
            }
            break;
        default:
            throw std::runtime_error("invalid benchmark");
        }
    };
    std::vector<Method> order{world, separate, fused};
    if (!mixed) {
        order.push_back(group);
        if constexpr (std::is_same_v<T, float>) {
            order.push_back(folded);
        }
    }
    std::array<timing::Samples, count> results;
    for (auto m : order) {
        run(m);
        if (m == world) {
            std::memcpy(ref.get(), output.get(), 3 * d.n * sizeof(T));
        } else if (m != folded && std::memcmp(ref.get(), output.get(), 3 * d.n * sizeof(T))) {
            throw std::runtime_error("mismatch");
        }
    }
    const auto reps = std::max<size_t>(1, (1 << 20) / d.n);
    for (size_t i = 0; i < passes; ++i) {
        std::shuffle(order.begin(), order.end(), rng);
        for (auto m : order) {
            run(m);
            results[m].push_back(timing::measure(events, d.n, reps, [&] { run(m); }));
        }
    }
    std::sort(order.begin(), order.end());
    for (auto m : order) {
        std::printf("%s,%zu,%zu,%s,%zu,%s,%zu,%s", layout, d.n, d.groups.size(),
                    S == Space::offset ? "offset" : "view", 8 * sizeof(T),
                    stream ? "stream" : "cached", passes, names[m]);
        results[m].print(results[world]);
    }
    std::fflush(stdout);
}

void run(size_t n, size_t passes, size_t page, uint64_t seed) {
    Data d(n);
    std::mt19937_64 rng(seed);
    timing::Events events;
    for (auto distribution : {Distribution::nearby, Distribution::mixed, Distribution::distant}) {
        const auto mixed = distribution == Distribution::mixed;
        const auto name = mixed                                  ? "scattered"
                          : distribution == Distribution::nearby ? "near"
                                                                 : "far";
        const auto c = camera(lowEye);
        randomData(d, n, page, c.eye, distribution);
        const auto measure = [&]<bool streaming>() {
            compare<Space::offset, streaming, float>(events, rng, d, c, name, passes, mixed);
            compare<Space::view, streaming, float>(events, rng, d, c, name, passes, mixed);
            compare<Space::view, streaming, double>(events, rng, d, c, name, passes, mixed);
        };
        measure.template operator()<false>();
        if (n >= 1 << 20) {
            measure.template operator()<true>();
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    const auto n = argc > 1 ? std::stoul(argv[1]) : 4096;
    const auto passes = argc > 2 ? std::stoul(argv[2]) : 15;
    const auto page = argc > 3 ? std::stoul(argv[3]) : 256;
    const auto seed = argc > 4 ? std::stoull(argv[4]) : 9953;
    if (!n || !page || page % 16 || n % 16 || n > 1 << 24 || passes < 3) {
        throw std::invalid_argument("use nonzero multiples of 16 and at least three passes");
    }
    const auto cpu = sched_getcpu();
    std::fprintf(stderr, "%s CPU %d %zu points %zu passes, %zu/group\n", __VERSION__, cpu, n,
                 passes, page);
    std::puts("distribution,points,groups,space,out_bits,stores,passes,method,cpu_ns,wall_ns,"
              "cycles,instructions,speedup10,speedup50,speedup90,wins");
    run(n, passes, page, seed);
    if (cpu != sched_getcpu()) {
        throw std::runtime_error("CPU changed");
    }
}
