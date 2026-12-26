// Expected RMS error for a random phase of each measured wind mode.
// Integrate the exact complex transfer over an entire subpixel cell.
#include "wind.modes.hpp"
#include <complex>
#include <cstdio>

namespace {
using namespace fly;
using Complex = std::complex<double>;
const atmosphere::Gusts basis{};
constexpr double slopes[]{.9, 6., 26., 125.};

double sq(double x) {
    return x * x;
}

double energy(const atmosphere::Gusts::Mode &m) {
    return .5 * (sq(m.sine.x) + sq(m.cosine.x));
}

double beta(double k) {
    double omega = std::sqrt(9.81 * k + .000074 * k * k * k);
    return .04 * .735 * sq(.0305) * k * k / omega;
}

Complex transfer(double rate, double freq) {
    return 1. / Complex{1., freq / rate};
}

double cosine(double x) {
    return (2. + std::cos(2. * pi * x)) / 3.;
}

double sinc2(double x) {
    return x == 0. ? 1. : sq(std::sin(pi * x) / (pi * x));
}

void sampling() {
    V3 d = unit({.91, .37, 0}), s = cross(zenith, d);
    for (double spacing : {2., 3., 4., 5., 6., 8., 12., 16., 32., 64.}) {
        double err[4]{}, variance[4]{}, base = 0.;
        for (auto &m : basis.modes) {
            V3 k = spacing * (d * m.cycles.x + s * m.cycles.y);
            double power = energy(m);
            double e = cosine(k.x) * cosine(k.y);
            double c = sinc2(k.x) * sinc2(k.y);
            double f = std::max(std::abs(k.x), std::abs(k.y));
            double t = std::clamp((f - .2) / .28, 0., 1.);
            double lowpass = 1. - t * t * (3. - 2. * t);
            double g[]{lowpass, lowpass * (1. + pi * pi / 3. * norm2(k)), lowpass * c / e, c / e};
            base += power;
            for (int i = 0; i < 4; i++) {
                err[i] += power * (1. + g[i] * g[i] * e - 2. * g[i] * c);
                variance[i] += power * g[i] * g[i] * e;
            }
        }
        std::printf("step %4.1f m", spacing);
        for (int i = 0; i < 4; i++) {
            std::printf("  %.4f rms/%.4f sigma", std::sqrt(err[i] / base),
                        std::sqrt(variance[i] / base));
        }
        std::puts("");
    }
}

void response() {
    for (double k : slopes) {
        for (double shelter : {.32, .4, .5, .625, .8, 1.}) {
            double err[4]{}, var = 0., open = 0., p = 0., q = 0.;
            for (double u : {1.2, 2., 3.5, 4.8, 5.5, 7., 10.}) {
                for (auto &m : basis.modes) {
                    double e = energy(m), freq = 2. * pi * m.drift;
                    Complex ref = transfer(beta(k) * u * sq(shelter), freq);
                    Complex first = transfer(beta(6.) * u, freq);
                    Complex a = k < 26. ? Complex{} : transfer(beta(k == 26. ? 6. : 26.) * u, freq);
                    Complex b = k < 26. ? first : transfer(beta(k) * u, freq);
                    double w = k < 26. ? sq(shelter) * beta(k) / beta(6.)
                                       : std::clamp(1. + .62 * std::log2(shelter), 0., 1.);
                    double alpha = k < 26. ? w : std::clamp((sq(shelter) - .105) / .895, 0., 1.);
                    double ratio = k < 26. ? w : alpha / (.35 + .65 * alpha);
                    Complex v[]{Complex{}, a + w * (b - a), a + alpha * (b - a),
                                a + ratio * (b - a)};
                    for (int i = 0; i < 4; i++) {
                        err[i] += e * std::norm(v[i] - ref);
                    }
                    var += e * std::norm(ref);
                    open += e;
                    p += e * std::real(std::conj(b - a) * (ref - a));
                    q += e * std::norm(b - a);
                }
            }
            std::printf("k %5.1f rad/m shelter %.3f sigma %.4f opt %.4f rel log %.4f linear %.4f "
                        "rational %.4f\n",
                        k, shelter, std::sqrt(var / open), p / q, std::sqrt(err[1] / var),
                        std::sqrt(err[2] / var), std::sqrt(err[3] / var));
        }
    }
}
} // namespace

int main() {
    sampling();
    response();
}
