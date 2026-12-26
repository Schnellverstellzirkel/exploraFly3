#include "nearby.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <ctime>
#include <numeric>
#include <random>
#include <vector>
// Controlled layout comparison. Both inputs and outputs switch between
// interleaved triples and one array per axis. All points share one cell.
// Encoding and any conversion between memory layouts are outside timing.
using namespace points;
using std::size_t;
constexpr Point origin{100000, -200000, 12000}, observer{99995, -200002, 11993};

template <class T> struct Axes {
    std::vector<T> x, y, z;

    void size(size_t n) {
        x.resize(n);
        y.resize(n);
        z.resize(n);
    }

    template <class P> void put(size_t i, P p) {
        x[i] = p.x;
        y[i] = p.y;
        z[i] = p.z;
    }
};

struct Input {
    std::vector<Point> world;
    std::vector<Local> cell;
    std::vector<nearby::Words> addr;
    Axes<double> world_axes;
    Axes<float> cell_axes;
    Axes<uint32_t> addr_axes;

    explicit Input(size_t n) : world(n), cell(n), addr(n) {
        world_axes.size(n);
        cell_axes.size(n);
        addr_axes.size(n);
        std::mt19937_64 random(8983);
        auto u = [&]() { return double(random() >> 11) * 0x1p-46 - 64; };
        for (size_t i = 0; i < n; ++i) {
            world[i] = origin + Point{u(), u(), u()};
            cell[i] = narrow(world[i] - origin);
            addr[i] = nearby::permute(layers::store(world[i]));
            world_axes.put(i, world[i]);
            cell_axes.put(i, cell[i]);
            addr_axes.put(i, addr[i]);
        }
    }
};

template <int format> auto make_window(Point ref) {
    if constexpr (format == 2) {
        return nearby::Window(ref);
    } else {
        return 0;
    }
}

template <int format>
[[gnu::noinline]] void triples(const Input &in, Local *__restrict__ output, Point ref) {
    [[maybe_unused]] const auto offset = narrow(origin - ref);
    [[maybe_unused]] const auto w = make_window<format>(ref);
    for (size_t i = 0; i < in.world.size(); ++i) {
        if constexpr (format == 0) {
            output[i] = narrow(in.world[i] - ref);
        }
        if constexpr (format == 1) {
            auto f = in.cell[i];
            output[i] = {f.x + offset.x, f.y + offset.y, f.z + offset.z};
        }
        if constexpr (format == 2) {
            output[i] = w.delta(in.addr[i]);
        }
    }
}

template <int format>
[[gnu::noinline]] void axes(const Input &in,
                            float *__restrict__ x,
                            float *__restrict__ y,
                            float *__restrict__ z,
                            Point ref) {
    [[maybe_unused]] const auto offset = narrow(origin - ref);
    [[maybe_unused]] const auto w = make_window<format>(ref);
    for (size_t i = 0; i < in.world.size(); ++i) {
        Local f{};
        if constexpr (format == 0) {
            f = narrow(Point{in.world_axes.x[i], in.world_axes.y[i], in.world_axes.z[i]} - ref);
        }
        if constexpr (format == 1) {
            f = {in.cell_axes.x[i] + offset.x, in.cell_axes.y[i] + offset.y,
                 in.cell_axes.z[i] + offset.z};
        }
        if constexpr (format == 2) {
            f = w.delta({in.addr_axes.x[i], in.addr_axes.y[i], in.addr_axes.z[i]});
        }
        x[i] = f.x;
        y[i] = f.y;
        z[i] = f.z;
    }
}

int64_t cpu() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t)) {
        throw std::runtime_error("clock");
    }
    return int64_t(t.tv_sec) * 1'000'000'000 + t.tv_nsec;
}

void run(size_t n) {
    Input in(n);
    std::vector<Local> out(n);
    Axes<float> planes;
    planes.size(n);
    constexpr std::array read3{triples<0>, triples<1>, triples<2>};
    constexpr std::array read1{axes<0>, axes<1>, axes<2>};
    const auto execute = [&](size_t k) {
        if (k % 2 == 0) {
            read3[k / 2](in, out.data(), observer);
        } else {
            read1[k / 2](in, planes.x.data(), planes.y.data(), planes.z.data(), observer);
        }
        asm volatile("" : : : "memory");
    };
    for (size_t k = 0; k < 6; k += 2) {
        execute(k);
        execute(k + 1);
        for (size_t i = 0; i < n; ++i) {
            if (out[i] != Local{planes.x[i], planes.y[i], planes.z[i]} ||
                !(norm2(widen(out[i]) - (in.world[i] - observer)) <= 1.e-8)) {
                throw std::runtime_error("different offsets");
            }
        }
    }
    std::array<size_t, 6> order{};
    std::iota(order.begin(), order.end(), size_t{0});
    std::mt19937_64 random(8984);
    std::array<std::array<double, 31>, 6> times{};
    size_t repeats = (size_t{1} << 21) / n;
    for (size_t r = 0; r < 31; ++r) {
        std::shuffle(order.begin(), order.end(), random);
        for (auto k : order) {
            const auto begin = cpu();
            for (size_t j = 0; j < repeats; ++j) {
                execute(k);
            }
            times[k][r] = double(cpu() - begin) / double(repeats * n);
        }
    }
    std::printf("%zu points, thread ns/point, p10, median, p90\n", n);
    constexpr std::array names{"world_f64", "cell_f32", "layers_96_near"};
    for (size_t k = 0; k < 6; ++k) {
        auto &t = times[k];
        std::sort(t.begin(), t.end());
        std::printf("%-16s %-9s %.4f  %.4f  %.4f\n", names[k / 2], k % 2 ? "axes" : "triples", t[3],
                    t[15], t[27]);
    }
}

int main() {
    run(1 << 12);
    run(1 << 21);
}
