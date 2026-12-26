#include "foil.hpp"
#include "wing.hpp"
#include <cstdio>
using namespace fly;

int main() {
    double area = 0, height = 0, closure = 0, zero = 0;
    for (int i = 0; i < 20000; i++) {
        double x = wyvern::span * .5 * (i + .5) / 20000.;
        auto section = wyvern::wingSection(x);
        auto p = section.point(x, 0);
        closure = std::max(closure, length(p - section.point(x, 1)));
        double strip = section.chord() * wyvern::span / 20000.;
        area += strip;
        // Thin-airfoil zero-lift offset for z/c = 4 m x(1-x).
        zero -= (section.incidence + 2 * section.camber) * strip;
        double t = (i + .5) / 20000.;
        height = std::max(height, 2 * wyvern::halfThickness(t, .12));
    }
    zero /= area;
    printf("Wing · %.5f m² target %.5f m² · peak thickness %.5f · closure %.3g m · α₀ %.4f°\n",
           area, wyvern::area, height, closure, deg(zero));
    return std::abs(area - wyvern::area) < .02 && std::abs(height - .12) < .0001 &&
                   closure < 1e-12 && std::abs(zero - Wyvern::zero) < 1e-9
               ? 0
               : 1;
}
