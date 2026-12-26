#include "nearby.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <numeric>
#include <random>
#include <vector>

// Measure one operation: turn already stored points into float offsets from
// one reference. Data generation, grouping, and encoding are outside timing.
using namespace points;

namespace {
using std::size_t;
using std::uint64_t;
constexpr size_t batch = 256;
constexpr Point reference{100000, -200000, 12000}; // exact in every dyadic grid

enum Method { World64, World32, Cell32, Fixed, Staggered, Body, Full, Near, Shared, Fused, Count };

constexpr std::array names{
    "world_f64", "world_f32", "cell_f32",       "axis_grid",        "offset_rows",
    "BCC",       "layers_96", "layers_96_near", "layers_64_shared", "layers_64_fused"};
static_assert(names.size() == Count);

struct Data {
    std::vector<Point> world, center;
    std::vector<Local> coarse, offsets;
    std::array<std::vector<Code>, 3> grid;
    std::vector<layers::Address> full;
    std::vector<nearby::Words> local;
    std::vector<uint32_t> blocks;
    std::vector<uint64_t> low;
    std::vector<Local> output;

    explicit Data(size_t n)
        : world(n), center(n / batch), coarse(n), offsets(n), full(n), local(n), blocks(n / batch),
          low(n), output(n) {
        for (auto &v : grid) {
            v.resize(n);
        }
        std::mt19937_64 random(0xE3F2);
        const auto jitter = [&] { return double(random() >> 11) * 0x1p-46 - 64; };
        const auto neighbor = [&] { return int64_t(random() % 3) - 1; };
        for (size_t g = 0; g < n / batch; ++g) {
            // A well-filled local workload with 256 points per group. The
            // same block can occur repeatedly, the points are independent.
            const auto id = layers::store(reference).block + neighbor() +
                            layers::nx * (neighbor() + layers::ny * neighbor());
            blocks[g] = uint32_t(id);
            const auto base = layers::block_origin(blocks[g]);
            const auto mid = layers::position(
                layers::site({base.x + layers::xy_count / 2, base.y + layers::xy_count / 2,
                              base.z + layers::z_count / 2}));
            center[g] = {std::round(mid.x), std::round(mid.y), std::round(mid.z)};
            for (size_t i = g * batch; i < (g + 1) * batch; ++i) {
                const Point p = center[g] + Point{jitter(), jitter(), jitter()};
                const auto delta = p - reference;
                if (std::abs(delta.x) >= 869 || std::abs(delta.y) >= 193025 ||
                    std::abs(delta.z) >= 2840 || std::abs(p.x) > limit.x - 1 ||
                    std::abs(p.y) > limit.y - 1 || std::abs(p.z) > limit.z - 1) {
                    throw std::runtime_error("outside fast path");
                }
                world[i] = p;
                coarse[i] = narrow(p);
                offsets[i] = narrow(p - center[g]);
                grid[0][i] = encode<Axis>(p);
                grid[1][i] = encode<Rows>(p);
                grid[2][i] = encode<BCC>(p);
                full[i] = layers::store(p);
                local[i] = nearby::permute(full[i]);
                if (full[i].block != blocks[g]) {
                    throw std::runtime_error("invalid grouping");
                }
                low[i] = layers::payload(full[i]);
            }
        }
    }
};

// For groups wholly inside the box. Grid spacings and local integer indices
// are exact in f32. The group origin is rounded once, which can add error.
inline Local fused(uint64_t u, Local origin) {
    constexpr uint32_t mask = (1u << 21) - 1;
    const auto x = uint32_t(u) & mask, y = uint32_t(u >> 21) & mask, z = uint32_t(u >> 42);
    return {std::fma(float(2 * x + (y & 1u)), float(layers::a * layers::unit), origin.x),
            std::fma(float(y), float(2 * layers::b * layers::unit), origin.y),
            std::fma(float(z), float(2 * layers::c * layers::unit), origin.z)};
}

template <Method M> [[gnu::noinline]] void read_points(Data &d, Point ref) {
    auto *__restrict__ out = d.output.data();
    const auto n = d.world.size();
    if constexpr (M == World64) {
        for (size_t i = 0; i < n; ++i) {
            out[i] = narrow(d.world[i] - ref);
        }
    } else if constexpr (M == World32) {
        const auto a = narrow(ref);
        for (size_t i = 0; i < n; ++i) {
            const auto p = d.coarse[i];
            out[i] = {p.x - a.x, p.y - a.y, p.z - a.z};
        }
    } else if constexpr (M == Fixed || M == Staggered || M == Body) {
        constexpr Grid G = M == Fixed ? Axis : M == Staggered ? Rows : BCC;
        const auto r = encode<G>(ref); // reference is exact, all points are nearby
        for (size_t i = 0; i < n; ++i) {
            out[i] = near_delta<G>(d.grid[G][i], r);
        }
    } else if constexpr (M == Full) {
        for (size_t i = 0; i < n; ++i) {
            out[i] = narrow(layers::restore(d.full[i]) - ref);
        }
    } else if constexpr (M == Near) {
        const nearby::Window window(ref);
        for (size_t i = 0; i < n; ++i) {
            out[i] = window.delta(d.local[i]);
        }
    } else {
        for (size_t g = 0; g < n / batch; ++g) {
            if constexpr (M == Cell32) {
                const auto a = narrow(d.center[g] - ref);
                for (size_t i = g * batch; i < (g + 1) * batch; ++i) {
                    const auto p = d.offsets[i];
                    out[i] = {p.x + a.x, p.y + a.y, p.z + a.z};
                }
            } else {
                const auto base = layers::block_origin(d.blocks[g]);
                const auto a = narrow(layers::position(layers::site(base)) - ref);
                for (size_t i = g * batch; i < (g + 1) * batch; ++i) {
                    if constexpr (M == Fused) {
                        out[i] = fused(d.low[i], a);
                    } else {
                        out[i] = narrow(layers::decode_shared(base, d.low[i]) - ref);
                    }
                }
            }
        }
    }
}

constexpr std::array kernels{read_points<World64>, read_points<World32>,   read_points<Cell32>,
                             read_points<Fixed>,   read_points<Staggered>, read_points<Body>,
                             read_points<Full>,    read_points<Near>,      read_points<Shared>,
                             read_points<Fused>};

int64_t cpu_ns() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("thread clock");
    }
    return int64_t(t.tv_sec) * 1000000000 + t.tv_nsec;
}

void run(size_t n) {
    Data d(n);
    std::array<double, Count> peak{};
    for (size_t k = 0; k < Count; ++k) {
        kernels[k](d, reference);
        for (size_t i = 0; i < n; ++i) {
            const auto e = norm2(widen(d.output[i]) - (d.world[i] - reference));
            if (!std::isfinite(e) || e > (k == World32 ? .02 * .02 : .0002 * .0002)) {
                throw std::runtime_error("incorrect local position");
            }
            if ((k == Shared || k == Near) &&
                d.output[i] != narrow(layers::restore(d.full[i]) - reference)) {
                throw std::runtime_error("shared results differ");
            }
            peak[k] = std::max(peak[k], e);
        }
    }
    const size_t reps = std::max(size_t(1), (size_t{1} << 21) / n);
    constexpr size_t passes = 31;
    std::array<std::array<double, passes>, Count> times{}, cpu{};
    std::array<size_t, Count> order{};
    std::iota(order.begin(), order.end(), size_t{0});
    std::mt19937_64 random(0xE3F3);
    double checksum = 0;
    for (size_t r = 0; r < passes; ++r) {
        std::shuffle(order.begin(), order.end(), random);
        for (auto k : order) {
            const auto fn = kernels[k];
            const auto cpu_start = cpu_ns();
            const auto start = std::chrono::steady_clock::now();
            for (size_t i = 0; i < reps; ++i) {
                fn(d, reference);
                asm volatile("" : : "r"(d.output.data()) : "memory");
            }
            const auto stop = std::chrono::steady_clock::now();
            cpu[k][r] = double(cpu_ns() - cpu_start) / double(n * reps);
            checksum += d.output[random() % n].x;
            times[k][r] =
                std::chrono::duration<double, std::nano>(stop - start).count() / double(n * reps);
        }
    }
    std::printf("%zu points, %zu reps x %zu shuffled passes, checksum %.9g\n", n, reps, passes,
                checksum);
    std::puts("nanoseconds/point     wall p10  median     p90   cpu p10  median     p90   peak um");
    for (size_t k = 0; k < Count; ++k) {
        auto &t = times[k];
        auto &c = cpu[k];
        std::sort(t.begin(), t.end());
        std::sort(c.begin(), c.end());
        std::printf("%-18s   %7.3f %7.3f %7.3f   %7.3f %7.3f %7.3f %9.3f\n", names[k], t[3], t[15],
                    t[27], c[3], c[15], c[27], std::sqrt(peak[k]) * 1.e6);
    }
}
} // namespace

int main() {
    run(size_t{1} << 12);
    run(size_t{1} << 21);
}
