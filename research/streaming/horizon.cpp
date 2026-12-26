#include "truth.hpp"
#include <cstdio>
using namespace truth;

namespace {
void require(bool ok, const char *message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}

uint16_t metres(double h) {
    return uint16_t(std::lround((h + 128.) * 16.));
}
} // namespace

int main() try {
    Field f{{10, 9}, Heights(90, metres(0))};
    V3 p{2., 4., 0.};
    const double pitch = std::atan(.25);
    Disc sun(rad(90), pitch, 129);
    f.measure();
    require(sun.visible(f, p) == 1., "Plane shadow");
    for (int y = 0; y < 9; y++) {
        f.heights[10 * y + 6] = metres(10.);
    }
    f.measure();
    auto vis = sun.visible(f, p);
    printf("Planar edge through solar centre %.10f\n", vis);
    require(std::abs(vis - .5) < 1.e-7, "Half-sun visibility");
    require(Disc(rad(90), pitch - .01, 11).visible(f, p) < 1.e-9, "Ridge light leak");
    require(Disc(rad(90), pitch + .01, 11).visible(f, p) > 1. - 1.e-9, "Above ridge");
    require(Disc(rad(-90), pitch - .01, 11).visible(f, p) > 1. - 1.e-9, "Sun behind ridge");
    require(Disc(rad(90), pitch - .01, 11).visible(f, {2., 4., 1.}) > 1. - 1.e-9,
            "Airborne receiver");
    require(std::abs(Disc(rad(90), std::atan(.125), 129).visible(f, {-2., 4., 0.}) - .5) < 1.e-7,
            "Offshore ridge");
    require(Disc(rad(-90), pitch - .01, 11).visible(f, {-2., 4., 0.}) > 1. - 1.e-9,
            "Offshore no intersection");
    Field ridge{{2, 2}, Heights{metres(100), metres(0), metres(0), metres(100)}};
    ridge.measure();
    double u = std::sqrt(.5);
    double slope = ridge.slope({.25, .75, 50.}, u, -u, .01, 20.);
    printf("Diagonal crossing slope %.10f\n", slope);
    require(std::abs(slope - 20. * u) < 1.e-9, "Diagonal occluder lost");
    ridge.bilinear = true;
    double tangent = ridge.slope({.25, .75, ridge.at(.25, .75)}, u, -u, .01, 20.);
    require(std::abs(tangent - 10. * u) < 1.e-9, "Bilinear tangent lost");
    double interior = ridge.slope({.25, .75, ridge.at(.25, .75) + 1.}, u, -u, .01, 20.);
    require(std::abs(interior - (10. * u - 2.)) < 1.e-9, "Bilinear maximum lost");
    double peak = 0, previous = 0;
    for (int i = 0; i <= 65536; i++) {
        double x = i / 32768. - 1., t = x * x;
        double exact = .5 + (std::asin(x) + x * std::sqrt(1. - t)) / pi;
        double poly = .5 + x * (5185. - t * (660. + t * 429.)) / 8192.;
        require(poly >= previous && poly <= 1., "Segment coverage not monotone");
        peak = std::max(peak, std::abs(poly - exact));
        previous = poly;
    }
    printf("Solar segment polynomial maximum absolute error %.9f\n", peak);
    require(peak < .00166, "Solar segment polynomial error");
    return 0;
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
