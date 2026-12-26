// Pick a small, well distributed set of transverse wave directions by
// numerical quadrature against the isotropic two-point covariance tensor.
#include "wind.modes.hpp"
#include <cstdio>
#include <vector>

using namespace fly;
using atmosphere::Gusts;

namespace {
using Seeds = std::array<uint32_t, Gusts::bands>;

struct Tensor {
    V3 diagonal, mixed;

    Tensor operator+(Tensor b) const { return {diagonal + b.diagonal, mixed + b.mixed}; }

    Tensor operator-(Tensor b) const { return {diagonal - b.diagonal, mixed - b.mixed}; }

    Tensor operator*(double k) const { return {diagonal * k, mixed * k}; }

    double squared() const { return norm2(diagonal) + 2 * norm2(mixed); }
};

Tensor square(V3 a) {
    return {hadamard(a, a), {a.x * a.y, a.x * a.z, a.y * a.z}};
}

// k E(k) on equal log intervals. Attenuate scales that average out
// over the aircraft, well short of the tick Nyquist limit.
double density(double wavelength) {
    double k = 2 * pi / wavelength, q = 65. * k;
    return std::pow(q, 5) / std::pow(1. + q * q, 17. / 6.) * std::exp(-7. * k * k);
}

std::array<double, Gusts::bands> wavelength;

void distribute() {
    constexpr int n = 16384;
    auto length = [](double i) { return 1600. * std::pow(14. / 1600., i / n); };
    double energy = 0;
    for (int i = 0; i < n; ++i) {
        energy += density(length(i + .5));
    }
    int j = 0;
    double sum = 0;
    for (int i = 0; i < n && j < Gusts::bands; ++i) {
        double power = density(length(i + .5));
        double target = energy * (j + .5) / Gusts::bands;
        if (sum + power >= target) {
            wavelength[j++] = length(i + (target - sum) / power);
        }
        sum += power;
    }
    for (auto w : wavelength) {
        std::printf("%.8f, ", w);
    }
    std::puts("");
}

struct Triple {
    V3 k[3];
    Tensor amplitude[3];

    Triple(int i, uint32_t seed, double norm) {
        Axes a = Gusts::frame(seed);
        V3 frame[]{a.right, a.forward, a.up};
        double length = wavelength[i];
        for (int j = 0; j < 3; ++j) {
            k[j] = frame[j] * (2 * pi / length);
            amplitude[j] = (square(frame[(j + 1) % 3]) + square(frame[(j + 2) % 3])) * (.5 / norm);
        }
    }

    Tensor operator()(V3 r) const {
        Tensor result{};
        for (int j = 0; j < 3; ++j) {
            result = result + amplitude[j] * std::cos(dot(k[j], r));
        }
        return result;
    }
};

struct Probe {
    V3 r;
    Tensor difference;
};

std::vector<Probe> targets(bool validation) {
    std::vector<Probe> sites;
    for (int s = 0; s < 17; ++s) {
        double d = 4. * std::pow(80., (s + (validation ? .5 : 0.)) / 16.);
        double longitudinal = 0, transverse = 0, sum = 0;
        for (int i = 0; i < 1024; ++i) {
            double length = 1600. * std::pow(14. / 1600., (i + .5) / 1024.);
            double x = 2 * pi * d / length;
            double power = density(length);
            double cl = 3 * (std::sin(x) - x * std::cos(x)) / (x * x * x);
            longitudinal += power * cl;
            transverse += power * (1.5 * std::sin(x) / x - .5 * cl);
            sum += power;
        }
        for (int i = 0; i < 64; ++i) {
            double angle = pi * (3. - std::sqrt(5.)) * (i + .33 * s) + (validation ? 1.27 : 0.);
            V3 n = orientation(angle, std::asin((i + .5) / 64.)).forward;
            Tensor isotropic{{1, 1, 1}, {}};
            Tensor target =
                isotropic * (transverse / sum) + square(n) * ((longitudinal - transverse) / sum);
            sites.push_back({n * d, target});
        }
    }
    return sites;
}

double score(const std::vector<Probe> &probes) {
    double sum = 0;
    for (auto &p : probes) {
        sum += p.difference.squared();
    }
    return std::sqrt(sum / (9 * probes.size()));
}

void update(std::vector<Probe> &probes, const Triple &mode, double sign) {
    for (auto &p : probes) {
        p.difference = p.difference + mode(p.r) * sign;
    }
}

double error(const std::vector<Probe> &probes, const Triple &mode) {
    double sum = 0;
    for (auto &p : probes) {
        sum += (p.difference - mode(p.r)).squared();
    }
    return sum;
}
} // namespace

int main() {
    distribute();
    auto training = targets(false), validation = targets(true);
    Seeds seeds;
    uint32_t state = 0x58ab901du;
    constexpr double norm = Gusts::bands;
    for (int i = 0; i < Gusts::bands; ++i) {
        seeds[i] = state;
        for (int j = 0; j < 12; ++j) {
            Gusts::random(state);
        }
    }
    for (int i = 0; i < Gusts::bands; ++i) {
        Triple mode(i, seeds[i], norm);
        update(training, mode, -1);
        update(validation, mode, -1);
    }
    auto report = [&](int iter) {
        std::printf("Pass %d · rms %.5f validation %.5f\n", iter, score(training),
                    score(validation));
    };
    report(0);
    for (int pass = 0; pass < 2; ++pass) {
        for (int j = 0; j < Gusts::bands; ++j) {
            int i = (j * 7 + pass * 5) % Gusts::bands;
            Triple old(i, seeds[i], norm);
            update(training, old, 1);
            update(validation, old, 1);
            double best = error(training, old);
            for (int trial = 0; trial < 64; ++trial) {
                Gusts::random(state);
                double e = error(training, Triple(i, state, norm));
                if (e < best) {
                    best = e;
                    seeds[i] = state;
                }
            }
            Triple chosen(i, seeds[i], norm);
            update(training, chosen, -1);
            update(validation, chosen, -1);
        }
        report(pass + 1);
    }
    for (auto seed : seeds) {
        std::printf("0x%08xu, ", seed);
    }
    std::puts("");
}
