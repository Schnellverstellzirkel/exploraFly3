#include "joint.hpp"

namespace fly::joint {
namespace {
uint32_t randBits(int i, int j, int m, uint32_t key) {
    uint32_t n = uint32_t(i & (m - 1)) * 0x5bb716afU + uint32_t(j & (m - 1)) * 0x96a8c153U + key;
    n ^= n >> 16;
    n *= 0x7feb352dU;
    n ^= n >> 15;
    n *= 0x846ca68bU;
    return n ^ (n >> 16);
}

double noise(double x, double y, int pitch, uint32_t key, double strength) {
    x /= pitch;
    y /= pitch;
    int i = int(std::floor(x)), j = int(std::floor(y));
    double u = x - i, v = y - j;
    auto contour = [&](double t, uint32_t s) {
        // A stepped joint near some contacts, a continuous ramp at others.
        double opening = (s & 255) / 255.;
        double r = std::clamp(.5 + (t - .5) * (.9 + .9 * opening) * pitch * .29, 0., 1.);
        return t + (r - t) * (strength * (s >> 24) * (1. / 255.));
    };
    uint32_t a = randBits(i, j, side / pitch, key), b = randBits(i + 1, j, side / pitch, key);
    uint32_t c = randBits(i, j + 1, side / pitch, key),
             d = randBits(i + 1, j + 1, side / pitch, key);
    auto h = [](uint32_t n) { return (int((n >> 8) & 65535) - 32768) * (1. / 32768.); };
    auto blend = [](double l, double r, double t) { return l + (r - l) * t; };
    double l = blend(h(a), h(b), contour(u, a ^ b));
    double r = blend(h(c), h(d), contour(u, c ^ d));
    return blend(l, r, blend(contour(v, a ^ c), contour(v, b ^ d), u));
}

int16_t shape(int x, int y, uint32_t seed) {
    double a = x + 4. * noise(x, y, 32, seed + 7, 0.) + 1.3 * noise(x, y, 8, seed + 5, 0.);
    double b = y + 4. * noise(x, y, 32, seed + 2, 0.) + 1.2 * noise(x, y, 8, seed + 4, 0.);
    double d = 2. * noise(a + 2., b - 3., 32, seed, 1.) +
               1. * noise(a + 11., b + 19., 16, seed + 1, 1.) + .54 * noise(a, b, 8, seed + 3, 1.);
    return int16_t(std::lround((32767. / 4.) * d));
}
} // namespace

Charts::Charts() {
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            values[y * side + x] = {shape(x, y, 8290711), shape(x, y, 218093)};
        }
    }
}
} // namespace fly::joint
