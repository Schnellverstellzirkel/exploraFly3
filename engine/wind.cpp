#include "wind.hpp"
#include "wind.thermal.hpp"

namespace fly {
namespace {
double smooth(double t) {
    t = std::clamp(t, 0., 1.);
    return t * t * (3 - 2 * t);
}

// One grid conversion serves all the terrain probes in a wind query.
// The interval and encoded bilinear surface match Terrain::elevation.
struct Surface {
    const Terrain &terrain;
    V3 centre;
    bool inside;

    Surface(const Terrain &field, V3 grid, double reach)
        : terrain(field), centre(grid * (1. / gridStep)),
          inside(grid.x >= reach && grid.y >= reach &&
                 grid.x < (field.width - 1) * gridStep - reach &&
                 grid.y < (field.height - 1) * gridStep - reach) {}

    double operator()(V3 d) const {
        double u = centre.x + d.x * (1. / gridStep), v = centre.y + d.y * (1. / gridStep);
        int w = terrain.width;
        if (!inside && !(u >= 0. && v >= 0. && u < w - 1 && v < terrain.height - 1)) {
            return 0.;
        }
        int i = int(u), j = int(v);
        const auto *a = terrain.values.data() + j * w + i;
        double x = u - i;
        double lo = a[0] + (a[1] - a[0]) * x;
        double hi = a[w] + (a[w + 1] - a[w]) * x;
        constexpr double scale = altitude(1) - altitude(0);
        return std::max(0., (lo + (hi - lo) * (v - j)) * scale + altitude(0));
    }
};

// A 3D horizon looking upwind. The offset in the denominator keeps
// small nearby obstacles from casting a disproportionate wind shadow.
// The distances were selected against 180 probes in research/wind.
struct Fetch {
    static constexpr double range[]{30,  60,  90,  110, 150,  210,  270,  340,  430,  510,
                                    590, 680, 810, 930, 1040, 1160, 1280, 1440, 1610, 1790};
    double up[std::size(range)], land, shelter;

    Fetch(const Surface &sample, double z, V3 down, double ground) {
        double slope = 0;
        for (size_t i = 0; i < std::size(range); ++i) {
            double d = range[i];
            up[i] = sample(-down * d);
            slope = std::max(slope, (up[i] - z) / (d + 45.));
        }
        shelter = smooth((slope - .03) / .58);
        // A footprint avoids switching roughness at every metre of coastline.
        static_assert(range[2] == 90 && range[6] == 270 && range[12] == 810);
        land = .36 * smooth(ground / 35.) + .28 * smooth(up[0] / 35.) + .19 * smooth(up[2] / 35.) +
               .11 * smooth(up[6] / 35.) + .06 * smooth(up[12] / 35.);
    }
};

// The neutral potential flow above a small sinusoidal hill decays as
// exp(-|k|h). Fit first and second differences on wind-aligned squares
// to this solution. See research/wind/transfer.py for the derivation.
struct Ring {
    double radius;
    double a0, a1, b0, b1; // first differences on axis and diagonals
    double c0, c1, d0, d1; // second differences, along the wind
    double e0, e1;         // mixed second difference
    size_t index = std::find(std::begin(Fetch::range), std::end(Fetch::range), radius) -
                   std::begin(Fetch::range);
};

constexpr Ring rings[]{
    {30, 0.809712, 0.064075, 0.121737, 0.386478, 0.978476, -0.545120, 0.164654, -0.022683, 0.565563,
     0.036638},
    {60, -0.230514, 0.634966, -0.092708, 0.662331, 0.428889, -0.201965, 0.213701, 0.009482,
     0.152903, 0.172584},
    {110, 0.092031, 0.152016, -0.015460, 0.394196, 0.557849, -0.323833, 0.143288, 0.012397,
     0.214057, 0.109730},
    {210, 0.005435, 0.435847, -0.023036, 0.527560, 0.597507, -0.325367, 0.195808, 0.001142,
     0.211228, 0.154941},
    {430, 0.015993, 0.374702, -0.010514, 0.463739, 0.605147, -0.331764, 0.187973, -0.002121,
     0.232393, 0.125536},
    {810, 0.009061, 0.371193, -0.010735, 0.457938, 0.530152, -0.263269, 0.158739, 0.023560,
     0.197494, 0.144820},
    {1610, 0.009492, 0.402550, -0.004886, 0.445514, 0.576995, -0.273049, 0.152190, 0.042748,
     0.213824, 0.154691},
    {3200, 0.002937, 0.383083, -0.001820, 0.204586, 0.596390, -0.179378, 0.103172, 0.038670,
     0.153019, 0.085942},
};

V3 bend(const Surface &sample, double ground, double h, V3 down, const Fetch &fetch) {
    V3 side = cross(zenith, down);
    double along = 0, across = 0, slope = 0, lateral = 0;
    for (const Ring &r : rings) {
        double d = r.radius;
        V3 x = down * d, y = side * d;
        double f = sample(x);
        double b = r.index == std::size(Fetch::range) ? sample(-x) : fetch.up[r.index];
        double l = sample(y), m = sample(-y);
        double fl = sample(x + y), fm = sample(x - y);
        double bl = sample(-x + y), bm = sample(-x - y);
        // Offset by just over a terrain sample for unresolved roughness.
        double t = (h + 12.) / d, g = 1. / (1 + t * t);
        double unit = .25 * g / d;
        double a = 2 * unit * g * (r.a0 + r.a1 * t);
        double q = unit * g * (r.b0 + r.b1 * t);
        slope += a * (f - b) + q * (fl + fm - bl - bm);
        lateral += a * (l - m) + q * (fl + bl - fm - bm);
        along += unit * (2 * (r.c0 * g + r.c1) * (2 * ground - f - b) +
                         (r.d0 * g + r.d1) * (2 * (l + m) - fl - fm - bl - bm));
        across += unit * (r.e0 * g + r.e1) * (fm + bl - fl - bm);
    }
    // Preserve the first-order solution over gentle relief. Above a
    // cliff, bound acceleration and rotate into the local tangent plane
    // without adding kinetic energy or changing flow parallel to the ridge.
    V3 correction = down * along + side * across;
    V3 gradient = down * slope + side * lateral;
    V3 flow = down + correction / std::sqrt(1. + norm2(correction) / (.42 * .42));
    double n = std::sqrt(1 + norm2(gradient));
    double lift = dot(flow, gradient) / n;
    return flow + (zenith - gradient / (1 + n)) * lift;
}

struct Wake {
    V3 flow;
    double sigma{}, detached{};
};

// A compact, clockwise roll below the separating shear layer. For one
// fixed crest the two velocity components are derivatives of the same
// (1-x²-z²)^3 streamfunction. Blend plausible crests to avoid suddenly
// changing the source when another upwind point overtakes it.
Wake recirculation(const Fetch &f, Point p, double ground, double h, V3 down, double speed,
                   double seconds) {
    if (f.shelter <= 0.) {
        return {};
    }
    constexpr double horizontal = 2., vertical = .63, aspect = vertical / horizontal;
    double along = 0., lift = 0., shear = 0., weight = 0., occupancy = 0.;
    for (size_t i = 0; i + 2 < std::size(f.range); ++i) {
        double rise = f.up[i] - ground, distance = f.range[i];
        if (rise <= h || rise <= .16 * (distance + 45.)) {
            continue;
        }
        // A steep face with a flatter or descending surface upstream.
        // Apply the minimum horizon angle per candidate. Using the
        // maximum across probes made the wake sensitive to one cliff.
        double face = rise / (distance + 45.);
        double beyond = (f.up[i + 2] - f.up[i]) / (f.range[i + 2] - distance);
        double w = smooth((face - .16) / .44) * smooth((face - beyond - .08) / .55) *
                   smooth((rise - h - .03 * (distance + 45.)) / (70. + .11 * distance));
        double x = (distance / rise - 2.1) / horizontal;
        double z = (h / rise - vertical) / vertical;
        double q = std::max(0., 1. - x * x - z * z);
        along += w * z * q * q;
        lift -= w * aspect * x * q * q;
        // Mixing length times the magnitude of the off-diagonal strain.
        shear += w * q * std::abs(q - 4 * z * z - aspect * aspect * (q - 4 * x * x));
        occupancy += w * smooth(q / .55) * smooth((.75 - z) / .65);
        weight += w;
    }
    if (weight <= 0.) {
        return {};
    }
    double side = dot(p - Point{}, cross(zenith, down));
    double pulse = .82 + .13 * atmosphere::Pulse(side / 1700. - seconds / 136.).sine +
                   .10 * atmosphere::Pulse(side / 930. + seconds / 83.).cosine;
    double gate = smooth(speed * 1.5 / 8.);
    double gain = 1.25 * pulse * gate / (weight + .25);
    // Each contribution removes a fraction of the remaining attached air.
    double detached = gate * (1. - std::exp(-4.4 * occupancy));
    return {(down * along + zenith * lift) * gain, .09 * shear * gain, detached};
}

// Fixed source points on a jittered lattice. The search covers a tilted
// column's full possible displacement, independent of terrain and time.
uint32_t mixSource(int64_t x, int64_t y) {
    uint32_t key = uint32_t(x) * 0x9e3779b9u + uint32_t(y) * 0x86d516e5u;
    uint32_t state = key * 747796405u + 2891336453u;
    uint32_t word = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// A source point is fixed for the life of the terrain, so selecting its
// material once from a nearby DTM pixel is safe for moving aircraft.
// Reject raised lakes without retaining a second full atlas on the CPU.
bool levelSurface(const Terrain &field, Point source) {
    V3 uv = (source - field.origin) / gridStep;
    int x = int(uv.x + .5), y = int(uv.y + .5);
    int w = field.width;
    if (x < 1 || y < 1 || x >= w - 1 || y >= field.height - 1) {
        return false;
    }
    const auto *c = field.values.data() + y * w + x;
    int count = 0;
    for (int d : {-w - 1, -w, -w + 1, -1, 1, w - 1, w, w + 1}) {
        count += std::abs(c[d] - c[0]) <= 1;
    }
    return count >= 4;
}

double heating(const Terrain &field, Point source, V3 sun) {
    if (levelSurface(field, source)) {
        return 0.;
    }
    // Surface slope at plume scale.
    constexpr double r = 30.;
    double e = field.ground(source + east * r), w = field.ground(source - east * r);
    double n = field.ground(source + north * r), s = field.ground(source - north * r);
    V3 normal = unit({w - e, s - n, 2 * r});
    double incidence = dot(normal, sun);
    if (incidence <= 0.) {
        return 0.;
    }
    // A soft horizon for absorption by a warm patch of finite area.
    double clearance = .1;
    for (double d : {90., 220., 500., 1100., 2400., 4800.}) {
        clearance = std::min(clearance, sun.z + (source.z - field.ground(source + sun * d)) / d);
    }
    return 235. * incidence * smooth(sun.z / .25) * smooth(.5 + clearance / .2) *
           smooth(source.z / 12.);
}

V3 convection(const Terrain &field, Point p, double seconds, V3 down, double speed, V3 sun) {
    using atmosphere::Thermal;
    constexpr double spacing = 320.;
    double depth = 920. + 500. * std::min(1., sun.z);
    if (p.z > altitude(UINT16_MAX) + depth * Thermal::top) {
        return {};
    }
    double radius = Thermal::extent * depth;
    V3 tilt = down * std::min(.65, speed * .09);
    Point last = p - tilt * std::min(p.z, depth * Thermal::top);
    auto index = [](double x) { return int64_t(std::floor(x / spacing)); };
    int64_t x0 = index(std::min(last.x, p.x) - radius), x1 = index(std::max(last.x, p.x) + radius);
    int64_t y0 = index(std::min(last.y, p.y) - radius), y1 = index(std::max(last.y, p.y) + radius);
    V3 sum{};
    for (auto y = y0; y <= y1; ++y) {
        for (auto x = x0; x <= x1; ++x) {
            uint32_t seed = mixSource(x, y);
            auto random = [&] { return atmosphere::Gusts::random(seed); };
            Point source{(x + .09 + .82 * random()) * spacing,
                         (y + .09 + .82 * random()) * spacing};
            V3 d = p - source;
            if (std::abs(d.x * down.y - d.y * down.x) > radius) {
                continue;
            }
            source.z = field.ground(source);
            d.z -= source.z;
            if (source.z <= 0 || d.z <= 0. || d.z >= depth * Thermal::top) {
                continue;
            }
            V3 r = d - (zenith + tilt) * d.z;
            if (norm2(r) > radius * radius) {
                continue;
            }
            // The column scales linearly with convective speed. Query its
            // unit shape first to avoid terrain shadows outside the plume.
            Thermal column{depth, .84 + .32 * random(), 1., 900. + 600. * random(), random(), tilt};
            V3 v = column.sample(d, seconds);
            if (norm2(v) == 0.) {
                continue;
            }
            double flux = heating(field, source, sun);
            if (flux > 0.) {
                // Deardorff velocity scale for a dry clear-weather scene.
                double velocity = std::cbrt(9.81 * depth * flux / (287. * 1.2 * 1005.));
                sum += v * velocity;
            }
        }
    }
    return sum;
}

const atmosphere::Gusts gusts;

V3 fluctuations(Point p, double seconds, V3 down, double speed) {
    V3 side = cross(zenith, down);
    V3 q = p - Point{};
    V3 u = gusts.sample({dot(q, down), dot(q, side), p.z}, seconds * speed);
    return down * u.x + side * u.y + zenith * u.z;
}

// Neutral log law close to the surface, then a smooth match to the
// free atmosphere. Interpolate roughness lengths in log space. The
// marine reference at 10 m is the wave generator's driving velocity.
struct Profile {
    double mean = 1.5, sigma = .025;
};

Profile profile(double h, double land) {
    constexpr double seaRoughness = .00002, groundRoughness = .18;
    constexpr double join = 300., top = 760.;
    if (h >= 1200.) {
        return {};
    }
    const double unitWind = 1. / std::log(1. + 10. / seaRoughness);
    double friction = .4 * unitWind;
    double sea = unitWind * std::log(1. + h / seaRoughness);
    if (land > 0) {
        double roughness = seaRoughness * std::exp(land * std::log(groundRoughness / seaRoughness));
        double base =
            unitWind * std::log(1. + join / seaRoughness) / std::log(1. + join / roughness);
        friction = .4 * base;
        if (h < join) {
            double local = base * std::log(1. + h / roughness);
            sea += (local - sea) * smooth((join - h) / (join - 60.));
        }
    }
    double mean = sea + (1.5 - sea) * smooth((h - 80.) / (top - 80.));
    // At the surface σ_u = 2.39 u*. Approach free-air intensity aloft.
    double height = h / 430.;
    double weight = smooth((1200. - h) / 800.) / (1. + height * height);
    double sigma = .025 + (2.39 * friction - .025) * weight;
    return {mean, sigma * smooth(h / 8.)};
}
} // namespace

V3 Wind::sample(const Terrain &field, Point p, double seconds) const {
    if (!(strength > 0 && breeze.speed >= 0)) {
        return {};
    }
    V3 down = direction();
    double ground = field.ground(p), h = p.z - ground;
    if (h <= 0.) {
        return {};
    }
    // Exclude the whole terrain footprint over open ocean.
    constexpr double reach = [] {
        double largest = 0.;
        for (const auto &ring : rings) {
            largest = std::max(largest, 1.415 * ring.radius);
        }
        for (double d : Fetch::range) {
            largest = std::max(largest, d);
        }
        return largest;
    }();
    V3 grid = p - field.origin;
    bool near = field.width > 1 && field.height > 1 && grid.x >= -reach && grid.y >= -reach &&
                grid.x <= field.width * gridStep + reach &&
                grid.y <= field.height * gridStep + reach;
    V3 thermal{};
    if (near && turbulence > 0. && sun.z > 0.) {
        thermal =
            convection(field, p, seconds, down, breeze.speed, sun) * (smooth(h / 40.) * turbulence);
    }
    if (breeze.speed == 0.) {
        return thermal * strength;
    }
    V3 flow = down;
    double land = 0;
    Wake wake;
    if (near) {
        Surface surface{field, grid, reach};
        Fetch f(surface, p.z, down, ground);
        land = f.land;
        if (turbulence > 0.) {
            wake = recirculation(f, p, ground, h, down, breeze.speed, seconds);
        }
        if (h < 2400.) {
            flow += (bend(surface, ground, h, down, f) - down) * smooth((2400. - h) / 800.);
        }
        flow *= 1. - .68 * f.shelter;
    }
    Profile layer = profile(h, land);
    flow *= layer.mean;
    if (turbulence > 0) {
        // Preserve the component parallel to the ridge.
        V3 attached = down * dot(flow, down) + zenith * flow.z;
        flow -= attached * (wake.detached * std::min(1., turbulence));
        double sigma = std::sqrt(layer.sigma * layer.sigma + wake.sigma * wake.sigma);
        flow += (fluctuations(p, seconds, down, breeze.speed) * sigma + wake.flow) * turbulence;
    }
    return (flow * breeze.speed + thermal) * strength;
}
} // namespace fly
