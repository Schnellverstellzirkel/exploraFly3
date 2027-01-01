#include "joint.hpp"

namespace fly::joint {
namespace {
uint32_t randBits(int i, int j, uint32_t key) {
    uint32_t n = uint32_t(i) * 0x5bb716afU + uint32_t(j) * 0x96a8c153U + key;
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    return n ^ (n >> 16);
}

double signedHeight(uint32_t n) {
    return (int((n >> 8) & 65535) - 32768) * (1. / 32768.);
}

double noise(double x, double y, int pitch, uint32_t key) {
    int mask = side / pitch - 1;
    x /= pitch;
    y /= pitch;
    int i = int(std::floor(x)), j = int(std::floor(y));
    auto at = [&](int u, int v) { return signedHeight(randBits(u & mask, v & mask, key)); };
    auto row = [&](int k) { return std::lerp(at(i, k), at(i + 1, k), x - i); };
    return std::lerp(row(j), row(j + 1), y - j);
}

// Each joint family cuts a field of tilted blocks. The fourth powers
// favour broad faces and narrow corners. Keep the offsets from the nearest
// lattice cells unwrapped, and wrap only their keys on the 256 m chart.
double blocks(double x, double y, uint32_t seed) {
    double u = x / 8., v = y / 16.;
    int i = int(std::floor(u)), j = int(std::floor(v));
    double sum = 0., weight = 0.;
    for (int r = j - 1; r <= j + 1; ++r) {
        for (int p = i - 1; p <= i + 1; ++p) {
            auto key = randBits(p & 31, r & 15, seed);
            auto bits = randBits(p & 31, r & 15, seed + 7);
            double dx = u - p - .5 - .32 * ((bits & 1023) / 511.5 - 1.);
            double dy = v - r - .5 - .32 * (((bits >> 10) & 1023) / 511.5 - 1.);
            double sx = dx * dx, sy = dy * dy;
            double d = .10 + 3. * (sx * sx + sy * sy);
            double w = 1. / (d * d * d);
            // Let a minority of cells form larger scarps.
            double q = (bits >> 20) / 4095., q2 = q * q;
            double h = signedHeight(key) * (.38 + 1.08 * q2 * q2 * q2 * q);
            h += .28 * ((key & 255) / 127.5 - 1.) * dx;
            h += .28 * ((key >> 24) / 127.5 - 1.) * dy;
            weight += w;
            sum += w * h;
        }
    }
    return sum / weight;
}

double smooth(double t) { return t * t * (3. - 2. * t); }

// A folded layer can cross several blocks. Its displacement varies
// continuously along strike. Offset successive contacts and vary the
// width of the exposed lip along each one.
double layers(double x, double y, uint32_t seed) {
    constexpr int beds = 12;
    double u = x / 32., v = y * (double(beds) / side);
    int i = int(std::floor(u)), j = int(std::floor(v));
    auto wrap = [](int k) { return (k % beds + beds) % beds; };
    auto at = [&](int p, int r) {
        auto q = randBits(p & 7, wrap(r), seed + 43);
        return (q & 1 ? 1. : -1.) * (.25 + .95 * std::abs(signedHeight(q)));
    };
    auto row = [&](int k) { return std::lerp(at(i, k), at(i + 1, k), smooth(u - i)); };
    double offset = signedHeight(randBits(3, wrap(j), seed + 21));
    double width = .07 * (1. + .45 * offset + .36 * noise(x, y, 32, seed + 32));
    double a = v - j;
    double lip = std::clamp(.5 + (a - .5 - .17 * offset) / width, 0., 1.);
    return std::lerp(row(j), row(j + 1), std::lerp(smooth(lip), a, .13));
}

int16_t shape(int x, int y, uint32_t seed) {
    double a = x + .78 * (2.5 * noise(x, y, 32, seed + 3) + .58 * noise(x, y, 8, seed + 5));
    double b = y + .78 * (4. * noise(x, y, 64, seed + 17) + 2.7 * noise(x, y, 32, seed + 1) +
                          .64 * noise(x, y, 8, seed + 4));
    double d = blocks(a, b, seed) + .80 * noise(a + 7., b - 3., 32, seed + 10) +
               .70 * layers(a, b, seed);
    return int16_t(std::lround((32767. / 4.) * std::clamp(d, -1.75, 1.75)));
}
} // namespace

Charts::Charts() {
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            values[y * side + x] = {shape(x, y, 8290711), shape(x, y, 218093)};
        }
    }
}
// Pack both signed shear charts in one repeatable, linearly sampled image.
// Rows -1 and N are periodic gutters. R preserves exact height codes, GB
// are the centred derivatives, A records curvature on each joint system.
std::vector<std::array<int16_t, 4>> Charts::atlas() const {
    constexpr int height = 2 * (side + 2);
    std::vector<std::array<int16_t, 4>> a(side * height);
    for (int k = 0; k < 2; ++k) {
        auto z = [&](int i, int j) {
            Codes p = values[(j & (side - 1)) * side + (i & (side - 1))];
            return int(k ? p.north : p.east);
        };
        for (int j = -1; j <= side; ++j) {
            for (int i = 0; i < side; ++i) {
                int l = z(i - 1, j), r = z(i + 1, j), b = z(i, j - 1), t = z(i, j + 1), c = z(i, j);
                a[(j + 1 + k * (side + 2)) * side + i] = {int16_t(c), int16_t((r - l) / 2),
                                                          int16_t((t - b) / 2),
                                                          int16_t((l + r + b + t - 4 * c) / 8)};
            }
        }
    }
    return a;
}
} // namespace fly::joint
