#pragma once
#include "spectrum.hpp"

namespace fly::water {

// A JONSWAP lobe translates in log frequency with speed times fetch.
// The two pages preserve respectively its height and slope power after
// viscous damping and partition into four FFT bands. Values scale amplitudes.
struct WaveBalance {
    static constexpr int width = 64;
    static constexpr int speeds = 24;
    static constexpr int rows = 2 * speeds;

    // Sample the shortest fetches more densely where the energy peak
    // approaches the upper wavenumber cutoff of the smallest band.
    static constexpr double coordinate(double shift) {
        return std::min({60. + 2.5 * shift, 60. + 3.5 * shift, 114. + 8. * shift});
    }

    static constexpr double logFetch(int x) {
        return std::max({(x - 60.) / 2.5, (x - 60.) / 3.5, (x - 114.) / 8.});
    }

    // Resolve the onset of gravity waves in a light breeze. Above
    // 4.28 m/s, slower-changing high-wind moments need fewer rows.
    static constexpr double speedCoordinate(double logSpeed) {
        return std::min(20.25 + 7.5 * logSpeed, 19.5 + 3. * logSpeed);
    }

    static constexpr double logVelocity(int y) {
        return std::max((y - 20.25) / 7.5, (y - 19.5) / 3.);
    }

    std::array<_Float16, width * rows * bands> gains;

    void build(Breeze base = {});
};
} // namespace fly::water
