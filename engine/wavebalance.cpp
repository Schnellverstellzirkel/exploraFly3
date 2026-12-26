#include "wavebalance.hpp"

namespace fly::water {
namespace {
constexpr int steps = 256;
using Speeds = std::array<double, WaveBalance::speeds>;
using Power = std::array<Speeds, 2 * bands>;
using Column = std::array<Power, WaveBalance::width>;
} // namespace

void WaveBalance::build(Breeze base) {
    if (base.speed == 0.) {
        gains.fill(_Float16(0.));
        return;
    }
    std::array<Spectrum, width> lobes;
    Speeds velocity, alpha;
    for (int y = 0; y < speeds; y++) {
        velocity[y] = std::exp2(logVelocity(y));
        alpha[y] = std::pow(velocity[y], .33);
    }
    for (int x = 0; x < width; x++) {
        lobes[x].breeze = base;
        lobes[x].breeze.fetch *= std::exp2(logFetch(x));
    }

    // At fixed U*fetch, the dimensionless JONSWAP lobe depends only on
    // the horizontal index. The amplitude ratio contributes U^(3*.22/2).
    double cutoff = 52. * 2. * pi / lengthScale.back();
    double span = std::log(cutoff / .05) / steps;
    Column column{};
    std::array<double, 2 * bands> ref{};
    Spectrum source;
    source.breeze = base;
    for (int i = 0; i < steps; i++) {
        double k = .05 * std::exp(span * (i + .5));
        double omega = std::sqrt(gravity * k + .000074 * k * k * k);
        double group = (gravity + 3. * .000074 * k * k) / (2. * omega);
        double friction = .0305 * base.speed;
        // The directional distribution has a mean squared cosine of .735.
        // Plant wind input per second versus viscous dissipation in cold water.
        double growth = .04 * .735 * friction * friction * k * k / omega;
        double loss = 4. * 1.5e-6 * k * k;
        Speeds net;
        for (int y = 0; y < speeds; y++) {
            double u = velocity[y];
            net[y] = std::max(0., 1. - loss / (growth * u * u));
        }
        std::array<double, width> density;
        for (int x = 0; x < width; x++) {
            density[x] = lobes[x].density(k) * (k * span);
        }
        double start = 1.;
        for (int b = 0; b < bands; b++) {
            double q = k * lengthScale[b] / (2. * pi);
            double t = std::clamp((q - 43.) / 18., 0., 1.);
            double next = b == bands - 1 ? 0. : t * t * (3. - 2. * t);
            double fraction = start * (1. - next);
            start = next;
            if (fraction == 0.) {
                continue;
            }
            double mass = source.density(k) * (k * span) * fraction;
            ref[b] += mass;
            ref[b + bands] += mass * k * k;
            for (int x = 0; x < width; x++) {
                double raw = density[x] * fraction;
                double age = growth * lobes[x].breeze.fetch / group;
                // Relax the equilibrium power over one fetch transit.
                // Divide by the undamped response to avoid applying
                // JONSWAP's finite-fetch suppression twice.
                for (int y = 0; y < speeds; y++) {
                    double f = net[y], t0 = age * velocity[y];
                    double e = raw * f * f * (1. + t0) / (1. + f * t0);
                    column[x][b][y] += e;
                    column[x][b + bands][y] += e * k * k;
                }
            }
        }
    }
    for (int x = 0; x < width; x++) {
        for (int y = 0; y < speeds; y++) {
            for (int b = 0; b < bands; b++) {
                for (int r = 0; r < 2; r++) {
                    int i = r * bands + b;
                    int address = ((r * speeds + y) * width + x) * bands + b;
                    gains[address] = _Float16(alpha[y] * std::sqrt(column[x][i][y] / ref[i]));
                }
            }
        }
    }
}
} // namespace fly::water
