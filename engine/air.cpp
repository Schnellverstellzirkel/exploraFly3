#include "air.hpp"

namespace fly::air {
namespace {
// Integrate the triangular ozone layer exactly on one monotone leg.
// x is chord distance from closest approach, b the impact parameter.
double ozoneColumn(double b2, double start, double end) {
    auto x = [&](double h) {
        double r = radius + h;
        return std::clamp(std::sqrt(std::max(0., r * r - b2)), start, end);
    };
    double l = x(10), m = x(25), r = x(40);
    if (l >= r) {
        return 0;
    }
    auto integral = [&](double t) {
        if (b2 <= 0) {
            return .5 * t * t;
        }
        return .5 * (t * std::sqrt(t * t + b2) + b2 * std::asinh(t / std::sqrt(b2)));
    };
    return ((2 * integral(m) - integral(l) - integral(r)) + (radius + 40) * (r - m) -
            (radius + 10) * (m - l)) /
           15;
}

// A monotone leg starts and ends at known altitudes. Each aerosol column
// only needs the part within 22 density scale heights.
double exponential(double b2, double start, double end, double scale) {
    constexpr double u[]{.09501250983763744, .2816035507792589, .4580167776572274,
                         .6178762444026438,  .755404408355003,  .8656312023878318,
                         .9445750230732326,  .9894009349916499};
    constexpr double w[]{.1894506104550685,  .1826034150449236, .1691565193950025,
                         .1495959888165767,  .1246289712555339, .0951585116824928,
                         .06225352393864789, .0271524594117541};
    double cap = radius + 22 * scale;
    end = std::min(end, std::sqrt(std::max(0., cap * cap - b2)));
    if (start >= end) {
        return 0;
    }
    double m = .5 * (end + start), h = .5 * (end - start);
    auto density = [&](double x) { return std::exp((radius - std::sqrt(b2 + x * x)) / scale); };
    double sum = 0;
    for (int i = 0; i < 8; i++) {
        sum += w[i] * (density(m - h * u[i]) + density(m + h * u[i]));
    }
    return h * sum;
}
} // namespace

V3 transmission(double h, double mu) {
    if (mu < horizon(h)) {
        return {};
    }
    double r = radius + h;
    double x = r * mu, b2 = r * r * std::max(0., 1 - mu * mu), end = std::sqrt(outer * outer - b2);
    auto leg = [&](double a, double b) {
        return rayleigh * exponential(b2, a, b, 8) +
               white * (mieLoss * exponential(b2, a, b, 1.2)) + ozone * ozoneColumn(b2, a, b);
    };
    return expMinus(x < 0 ? leg(0, -x) + leg(0, end) : leg(x, end));
}

void Sun::build() {
    double H = tangent(top);
    for (int y = 0; y < height; y++) {
        double rho = H * y / (height - 1);
        double r = std::sqrt(radius * radius + rho * rho);
        double lo = outer - r, hi = H + rho;
        for (int x = 0; x < width; x++) {
            double d = lo + (hi - lo) * x / (width - 1);
            double mu = d > 0 ? (H * H - rho * rho - d * d) / (2 * r * d) : 1;
            at(x, y) = pack(transmission(r - radius, std::clamp(mu, horizon(r - radius), 1.)), 1);
        }
    }
}

V3 Sun::atHeight(double h, double mu) const {
    h = std::clamp(h, 0., top);
    if (mu < horizon(h)) {
        return {};
    }
    double H = tangent(top), rho = tangent(h), lo = top - h;
    return sample((toSpace(h, mu) - lo) / (rho + H - lo), rho / H);
}
} // namespace fly::air

namespace fly::air {
namespace {
// Remap [-0.20,1] with extra samples for low sun. The lower limit lies
// below the geometric horizon even at the top of our atmosphere.
double inverseSunMap(double t) {
    return t < 0 ? t * (.2 - .8 * t) : t * (.2 + .8 * t);
}
} // namespace

V3 Scatter::atHeight(double h, double mu) const {
    double t = std::copysign((std::sqrt(.04 + 3.2 * std::abs(mu)) - .2) / 1.6, mu);
    double lo = (std::sqrt(.68) - .2) / 1.6;
    return sample((t + lo) / (1 + lo), std::sqrt(std::clamp(h / top, 0., 1.)));
}

void Scatter::build(const Sun &sun, int elevationSteps, int azimuthSteps, int along) {
    // All Sun angles at one altitude share the same ray geometry, extinction
    // and feedback coefficient. Only sunlight visibility varies with azimuth.
    constexpr double albedo = .18;
    double lo = (std::sqrt(.68) - .2) / 1.6;
    double cosSun[width], sinSun[width];
    for (int x = 0; x < width; x++) {
        cosSun[x] = inverseSunMap((1 + lo) * x / (width - 1) - lo);
        sinSun[x] = std::sqrt(std::max(0., 1 - cosSun[x] * cosSun[x]));
    }
    for (int y = 0; y < height; y++) {
        double h = top * y * y / ((height - 1.) * (height - 1.)), r = radius + h;
        V3 ambient[width]{}, gain{};
        double cut = horizon(h);
        for (bool ground : {false, true}) {
            for (int j = 0; j < elevationSteps; j++) {
                // Separate the two sides of the limb. The Jacobian of t^2
                // cancels the 1/2 from the spherical mean over elevation.
                double span = (ground ? -1 : 1) - cut, t = (j + .5) / elevationSteps;
                double mu = cut + span * t * t;
                double weight = std::abs(span) * t / elevationSteps;
                double radial = r * mu;
                double horizontal = std::sqrt(1 - mu * mu);
                double distance =
                    ground ? (-radial -
                              std::sqrt(std::max(0., radial * radial - h * (2 * radius + h))))
                           : toSpace(h, mu);
                V3 through = white;
                auto gather = [&](double d, double alt, V3 k, bool reflected) {
                    double localCos = (r + mu * d) / (radius + alt),
                           localSin = d * horizontal / (radius + alt);
                    for (int a = 0; a < azimuthSteps; ++a) {
                        double lateral = localSin * std::cos(pi * (a + .5) / azimuthSteps);
                        for (int x = 0; x < width; ++x) {
                            double solar = localCos * cosSun[x] + lateral * sinSun[x];
                            V3 light = sun.atHeight(alt, solar);
                            if (reflected) {
                                light *= std::max(0., solar);
                            }
                            ambient[x] += hadamard(light, k);
                        }
                    }
                };
                for (int i = 0; i < along; ++i) {
                    double a = double(i) / along, b = double(i + 1) / along;
                    double from = ground ? (2 - a) * a : a * a, to = ground ? (2 - b) * b : b * b;
                    double d = distance * (from + to) * .5, delta = distance * (to - from);
                    double alt = std::max(0., std::sqrt(r * r + d * (d + 2 * radial)) - radius);
                    V3 ext = extinction(alt), scatter = rayleigh * std::exp(-alt / 8) +
                                                        white * (mie * std::exp(-alt / 1.2));
                    V3 tr = expMinus(ext * delta);
                    V3 integral{(1 - tr.x) / ext.x, (1 - tr.y) / ext.y, (1 - tr.z) / ext.z};
                    V3 k = hadamard(hadamard(through, integral), scatter) * weight;
                    gain += k;
                    gather(d, alt, k / (4 * pi * azimuthSteps), false);
                    through = hadamard(through, tr);
                }
                if (ground) {
                    gather(distance, 0, through * (albedo * weight / (pi * azimuthSteps)), true);
                }
            }
        }
        V3 boost{1 / (1 - gain.x), 1 / (1 - gain.y), 1 / (1 - gain.z)};
        for (int x = 0; x < width; x++) {
            at(x, y) = pack(hadamard(boost, ambient[x]), 1);
        }
    }
}
} // namespace fly::air
