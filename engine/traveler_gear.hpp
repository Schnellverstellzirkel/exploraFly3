#pragma once
#include "traveler_flight.hpp"

namespace fly::traveler {
struct Gear {
    bool grounded{}, crashed{};
    double landingSpeed{}; // Last touchdown closing speed along the surface normal, m/s.
    double steering{};     // Caster angle right of forward, rad.
    std::array<double, 3> compression{}, rimSpeed{}; // Metres, m/s in tyres order.

    // Borrow the site only for the duration of a call. Approach::surface
    // returns the same local height for a bridge deck as for the renderer.
    struct Surface {
        template <class Site>
        Surface(const Site &site)
            : context(&site), height([](const void *s, double x, double y) -> double {
                  return static_cast<const Site *>(s)->surface(x, y);
              }) {}

        double operator()(double x, double y) const { return height(context, x, y); }

      private:
        const void *context;
        double (*height)(const void *, double, double);
    };

    void reset() { *this = {}; }
    void takeover(Flight &flight, Surface site);

    // Advance Flight and gear together once. A crash latches the last
    // valid state until the caller resets or starts another takeover.
    void step(Flight &flight, const Pilot &pilot, Surface site, double dt = 1. / 240.);
};
} // namespace fly::traveler
