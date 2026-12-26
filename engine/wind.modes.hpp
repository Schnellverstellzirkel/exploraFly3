#pragma once
#include "space.hpp"
#include <array>
#include <cstdint>

namespace fly::atmosphere {
// Fold one cycle into an odd quarter-wave polynomial. The derivative
// vanishes at either fold. See research/wind/pulse.py for coefficients.
template <class T> inline T quarter(T x) {
    T d = x * x - 1.;
    return x * (1. + d * (-.5 + d * (.06657485612852995 +
                                     d * (-.004074910535766935 +
                                          d * (.0001431520354051389 - d * 3.407870533657167e-6)))));
}

struct Pulse {
    double sine, cosine;

    explicit Pulse(double cycles) {
        double r = cycles - std::nearbyint(cycles);
        double x = 1. - 4. * std::abs(r);
        cosine = quarter(x);
        sine = quarter(std::copysign(1. - std::abs(x), r));
    }
};

// Orthogonal wave-vector triples provide exact equal component energy
// before applying measured anisotropy in the local wind frame.
struct Gusts {
    struct Mode {
        V3 cycles, sine, cosine;
        double drift, phase;
    };

    static constexpr int bands = 24;
    std::array<Mode, 3 * bands> modes;

    static double random(uint32_t &seed) {
        seed = 1664525u * seed + 1013904223u;
        return (seed + .5) / 4294967296.;
    }

    static Axes frame(uint32_t &seed) {
        double heading = 2 * pi * random(seed);
        double pitch = std::asin(2 * random(seed) - 1);
        return orientation(heading, pitch, 2 * pi * random(seed));
    }

    Gusts() {
        // Equal-energy wavelength quantiles and optimized rotations from
        // research/wind/temper.cpp. Both transverse polarizations share
        // one phase reduction, with alternating handedness.
        constexpr double wavelength[bands]{
            565.21988287, 403.81083142, 333.91658353, 288.88503460, 255.48340380, 228.80613606,
            206.50306630, 187.26985902, 170.30913600, 155.09878586, 141.27890248, 128.59125362,
            116.84446187, 105.89275975, 95.62233189,  85.94204071,  76.77668218,  68.06151104,
            59.73691746,  51.74169651,  44.00159985,  36.40341343,  28.71468513,  20.15962670,
        };
        constexpr uint32_t rotations[bands]{
            0xdfc5e0c7u, 0x1679e71fu, 0xe07dc48bu, 0xca723a90u, 0x28f57e1cu, 0xcd725352u,
            0x9ae451a5u, 0xa2977524u, 0x188fb689u, 0x7b2b41b4u, 0x9d58254cu, 0x0dc1e28au,
            0x2579ddc7u, 0xddf16b80u, 0xbf7282f8u, 0xa5eff65fu, 0x69fe9dc3u, 0x64617929u,
            0xae25dc3bu, 0x8a0af281u, 0x7252384fu, 0x9acd9730u, 0xa2047b09u, 0xd81c9559u,
        };
        // M maps unit isotropic variance to neutral surface-layer ratios,
        // with u'w' = -u*². Map wave vectors by M^-T so k dot a stays zero.
        constexpr double u = 2.39, v = 1.92 / u, shear = -1 / (u * u);
        const double w = std::sqrt(1.25 * 1.25 / (u * u) - shear * shear);
        auto velocity = [&](V3 a) { return V3{a.x, v * a.y, shear * a.x + w * a.z}; };
        auto wave = [&](V3 k) { return V3{k.x - shear * k.z / w, k.y / v, k.z / w}; };
        const double gain = 1. / std::sqrt(double(bands));
        for (int i = 0; i < bands; ++i) {
            uint32_t seed = rotations[i];
            double length = wavelength[i];
            Axes a = frame(seed);
            V3 axes[]{a.right, a.forward, a.up};
            for (int j = 0; j < 3; ++j) {
                V3 n = wave(axes[j]) / length;
                double sweeping = (random(seed) + random(seed) - 1) * .18 / length;
                double sign = (i + j) % 2 ? 1. : -1.;
                modes[3 * i + j] = {n, velocity(axes[(j + 1) % 3]) * gain,
                                    velocity(axes[(j + 2) % 3]) * (sign * gain),
                                    -1.16 * n.x + sweeping, random(seed)};
            }
        }
    }

    V3 sample(V3 position, double travel) const {
#if defined(__GNUC__) || defined(__clang__)
        // Paired reductions map to SSE2 without changing target flags.
        // Every mode's absolute phase coefficients sum to less than one.
        if (std::max({std::abs(position.x), std::abs(position.y), std::abs(position.z),
                      std::abs(travel)}) < 0x1p50) {
            static_assert(3 * bands % 2 == 0);
            using Pair = double __attribute__((vector_size(16)));
            Pair u{}, v{}, w{};
            for (int i = 0; i < 3 * bands; i += 2) {
                const auto &a = modes[i], &b = modes[i + 1];
                Pair spatial = Pair{a.cycles.x, b.cycles.x} * position.x +
                               Pair{a.cycles.y, b.cycles.y} * position.y +
                               Pair{a.cycles.z, b.cycles.z} * position.z;
                Pair q = Pair{a.phase, b.phase} + spatial + Pair{a.drift, b.drift} * travel;
                // Round to the nearest whole cycle with the IEEE default
                // rounding mode for |q| < 2^51.
                constexpr double shift = 0x1.8p52;
                Pair r = q - ((q + shift) - shift);
                Pair x = 1. - 4. * Pair{std::abs(r[0]), std::abs(r[1])};
                Pair c = quarter(x);
                Pair s = quarter(Pair{std::copysign(1. - std::abs(x[0]), r[0]),
                                      std::copysign(1. - std::abs(x[1]), r[1])});
                u += Pair{a.sine.x, b.sine.x} * s + Pair{a.cosine.x, b.cosine.x} * c;
                v += Pair{a.sine.y, b.sine.y} * s + Pair{a.cosine.y, b.cosine.y} * c;
                w += Pair{a.sine.z, b.sine.z} * s + Pair{a.cosine.z, b.cosine.z} * c;
            }
            return {u[0] + u[1], v[0] + v[1], w[0] + w[1]};
        }
#endif
        V3 sum{};
        for (auto &m : modes) {
            double phase = m.phase + dot(m.cycles, position) + m.drift * travel;
            Pulse p(phase);
            sum += m.sine * p.sine + m.cosine * p.cosine;
        }
        return sum;
    }
};

} // namespace fly::atmosphere
