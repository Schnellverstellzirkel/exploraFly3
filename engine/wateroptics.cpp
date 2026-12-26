#include "wateroptics.hpp"
#include <bit>
#include <cmath>
#include <numbers>

namespace fly::water {
namespace {
constexpr int minNm = 380, maxNm = 760, step = 5;
constexpr int count = (maxNm - minNm) / step + 1;
constexpr double index2 = 16. / 9., internal = 1.7;

// Pure water absorption in inverse metres, 10 nm spacing. Sources and
// optical model validation are listed in research/lakewater/README.md.
constexpr double waterAbsorption[] = {.0100,  .0088, .00663, .00473, .00454, .00495, .00635, .00922,
                                      .00979, .0106, .0127,  .0150,  .0204,  .0325,  .0409,  .0434,
                                      .0474,  .0565, .0619,  .0695,  .0896,  .1351,  .2224,  .2644,
                                      .2755,  .2916, .3108,  .3400,  .4100,  .4390,  .4650,  .5160,
                                      .6240,  .8270, 1.231,  1.6211, 2.5319, 2.7334, 2.771};
static_assert(std::size(waterAbsorption) == 1 + (maxNm - minNm) / 10);

struct Band {
    V3 response;
    double water, cdom, absorption, waterBack, mineralBack;
    double red, blue;
};

V3 spectralResponse(double nm) {
    // Piecewise 1931 two-degree observer fit by Wyman, Sloan and Shirley.
    auto lobe = [&](double centre, double left, double right) {
        double x = (nm - centre) * (nm < centre ? left : right);
        return std::exp(-.5 * x * x);
    };
    double x = .362 * lobe(442., .0624, .0374) + 1.056 * lobe(599.8, .0264, .0323) -
               .065 * lobe(501.1, .0490, .0382);
    double y = .821 * lobe(568.8, .0213, .0247) + .286 * lobe(530.9, .0613, .0322);
    double z = 1.217 * lobe(437., .0845, .0278) + .681 * lobe(459., .0385, .0725);
    V3 rgb{3.2404542 * x - 1.5371385 * y - .4985314 * z,
           -.9692660 * x + 1.8760108 * y + .0415560 * z,
           .0556434 * x - .2040259 * y + 1.0572252 * z};
    // Planck reference illuminant. The normalization cancels units and
    // ensures a spectrally flat reflector returns neutral linear RGB.
    double q = 550. / nm;
    return rgb * (q * q * q * q * q / std::expm1(1.438777e7 / (nm * 6500.)));
}

std::array<Band, count> wavelengths() {
    std::array<Band, count> result{};
    V3 white{};
    for (int i = 0; i < count; ++i) {
        double nm = minNm + i * step;
        auto &b = result[i];
        b.response = spectralResponse(nm);
        white += b.response;
        int j = i * step / 10, k = std::min(j + 1, int(std::size(waterAbsorption)) - 1);
        b.water = std::lerp(waterAbsorption[j], waterAbsorption[k], (i * step % 10) * .1);
        b.cdom = std::exp(-.017 * (nm - 440.));
        b.absorption = .23 + .77 * std::exp(-.015 * (nm - 440.));
        b.waterBack = .0007 * std::pow(550. / nm, 4.32);
        b.mineralBack = std::pow(550. / nm, .811);
        // A quadratic spectrum times a 6500 K reference illuminant.
        // Solve for these basis weights in linear RGB below.
        double t = (nm - 550.) * .01;
        b.red = t;
        b.blue = t * t;
    }
    V3 r{}, g{}, b{};
    for (auto &q : result) {
        q.response = hadamard(q.response, {1. / white.x, 1. / white.y, 1. / white.z});
        r += q.response * q.red;
        g += q.response * (1. - q.red - q.blue);
        b += q.response * q.blue;
    }
    // Project the basis into the renderer's working primaries. This
    // gives a 3x3 spectral filter using just three texture lookups.
    double determinant = dot(r, cross(g, b));
    for (auto &q : result) {
        V3 basis{q.red, 1. - q.red - q.blue, q.blue};
        V3 v =
            (cross(g, b) * basis.x + cross(b, r) * basis.y + cross(r, g) * basis.z) / determinant;
        q.red = v.x;
        q.blue = v.z;
    }
    return result;
}

struct Path {
    double deep, column, bottom;
};

// Optical depths are nonnegative. Reduce exp(-x) to an exact binary
// scale and a [3/3] Padé approximation on [-ln(2)/2, ln(2)/2].
// The clamped tail is below 5e-18, well under FP16 table precision.
double transmission(double x) {
    x = std::min(x, 40.);
    int octave = int(x * std::numbers::log2e + .5);
    double r = octave * std::numbers::ln2 - x;
    double scale = std::bit_cast<double>(uint64_t(1023 - octave) << 52);
    double a = 120. + 12. * r * r;
    double b = r * (60. + r * r);
    return scale * ((a + b) / (a - b));
}

Path paths(Band band, Suspension medium) {
    double a =
        band.water + medium.cdom * band.cdom + medium.mass * medium.absorption * band.absorption;
    double bb = band.waterBack + medium.mass * medium.backscatter * band.mineralBack;
    double k = a + bb, u = bb / k;
    // Lee et al. shallow-water model. The shader rescales depth by
    // Snell-refracted sun/view path lengths before table access.
    return {u * (.089 + .125 * u), k * (1. + 1.03 * std::sqrt(1. + 2.4 * u)),
            k * (1. + 1.04 * std::sqrt(1. + 5.4 * u))};
}
} // namespace

Suspension suspension(Basin basin, double load) {
    // Ranges describe catchment types, independent of camera or time.
    // These are estimates, not local measurements.
    auto concentration = [&](double lo, double hi) { return lo * std::pow(hi / lo, load); };
    switch (basin) {
    case Basin::Mineral:
        return {concentration(.16, 8.), concentration(.003, .084), .026, .0203};
    case Basin::Marine:
        return {concentration(.06, 3.), concentration(.016, .16), .026, .0203};
    case Basin::Humic:
        return {concentration(.12, 1.2), concentration(.18, 5.), .026, .0203};
    case Basin::Clay:
        return {concentration(3., 90.), concentration(.14, .55), .18, .012};
    }
    return {};
}

void OpticsTable::build() {
    const auto bands = wavelengths();
    for (int y = 0; y < loads * families; ++y) {
        auto medium = suspension(Basin(y / loads), double(y % loads) / (loads - 1));
        std::array<Path, count> optical;
        for (int i = 0; i < count; ++i) {
            optical[i] = paths(bands[i], medium);
        }
        for (int x = 0; x < depths; ++x) {
            double h =
                x == depths - 1 ? 1.e5 : std::expm1(std::log(4096.) * x / (depths - 1)) / 16.;
            V3 white{}, red{}, blue{}, bed{};
            for (int i = 0; i < count; ++i) {
                auto p = optical[i];
                auto &w = bands[i];
                double t = transmission(p.bottom * h);
                double r = p.deep * (1. - transmission(p.column * h)) + t * (substrate / pi);
                double bounce = 1. / (1. - internal * r);
                V3 returned = w.response * (pi / index2 * r * bounce);
                white += returned;
                red += returned * w.red;
                blue += returned * w.blue;
                bed += w.response * (t / index2 * bounce * bounce);
            }
            auto write = [&](int page, V3 v, double a) {
                int offset = 4 * ((page * loads * families + y) * depths + x);
                samples[offset] = _Float16(v.x);
                samples[offset + 1] = _Float16(v.y);
                samples[offset + 2] = _Float16(v.z);
                samples[offset + 3] = _Float16(a);
            };
            write(0, white, bed.x);
            write(1, red, bed.y);
            write(2, blue, bed.z);
        }
    }
}
} // namespace fly::water
