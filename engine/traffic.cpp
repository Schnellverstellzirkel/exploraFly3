#include "traffic.hpp"
#include "height_mesh.hpp"

namespace fly {
namespace {
// Mirror roadFinish's two lanes each way. On this survey the long S1200
// crosses the whole tile. Short clipped fragments have no through route.
double span(const RoadLine &line) {
    if (line.type != 1200)
        return 0.;
    auto a = line.nodes.front(), b = line.nodes.back();
    return std::hypot(b.x - a.x, b.y - a.y);
}

constexpr V3 paint[] = {{.82, .81, .77},   {.045, .081, .134}, {.186, .024, .012},
                        {.23, .237, .246}, {.035, .037, .042}, {.41, .367, .319}};

// Reuse all four contacts for stationary and moving vehicles.
std::optional<Vehicle> supported(Point p, V3 f, Vehicle::Body type, bool crew, V3 color,
                                 double phase, const HeightMesh &ground,
                                 std::span<const RoadSpan> decks) {
    V3 r = cross(f, zenith);
    auto &body = Vehicle::size[type];
    double track = body.halfWidth - .115;
    auto support = [&](int x, int y) {
        Point foot = p + r * (x * track) + f * (y * body.halfBase);
        double h = ground.height(foot.x, foot.y);
        for (auto &deck : decks)
            h = deck.elevation(foot.x, foot.y, h);
        return h;
    };
    double lf = support(-1, 1), rf = support(1, 1), lb = support(-1, -1), rb = support(1, -1);
    p.z = .25 * (lf + rf + lb + rb);
    if (!std::isfinite(p.z))
        return {};
    // Least-squares body plane and the one remaining suspension mode.
    f.z = (lf + rf - lb - rb) * .25 / body.halfBase;
    r.z = (rf + rb - lf - lb) * .25 / track;
    V3 up = unit(cross(r, f));
    f = unit(f);
    return Vehicle{type, crew, color, p, {cross(f, up), f, up}, phase, .25 * (rf + lb - lf - rb)};
}

struct Lot {
    Point origin;
    double angle, pitch;
};
struct Row {
    Lot lot;
    double start, offset;
    int stalls, occupied;
    bool reverse;
};

// Axes and row centres from the aerial survey. Each row keeps the
// observed approximate occupancy. The individual vehicles are generated.
constexpr Lot hall{{500.97, 453.02, 0}, .938, 2.90};
constexpr Lot annex{{383., 332., 0}, .225, 2.90};
constexpr Lot mill{{240.12, 951.96, 0}, -.8124, 2.83};
constexpr Row rows[] = {
    {hall, -39.1, 95.35, 24, 10, false},  {hall, -39.3, 82.4, 42, 12, true},
    {hall, -39.3, 76.6, 42, 16, false},   {hall, -39.3, 62.5, 42, 24, true},
    {hall, -39.3, 56.7, 42, 29, false},   {hall, -37.7, 43.0, 41, 19, true},
    {hall, 58.5, 22.95, 18, 15, false},   {hall, 69.5, 9.0, 13, 7, true},
    {hall, 69.3, -12., 14, 10, false},    {hall, 69.9, -26.20, 13, 8, true},
    {annex, -39.2, 26.1, 34, 14, false},  {annex, -37.6, 13., 32, 4, true},
    {annex, -38.2, 7.2, 32, 7, false},    {annex, -39.9, -7., 33, 9, true},
    {annex, -37.4, -12.8, 32, 6, false},  {annex, -39.5, -25.3, 33, 8, true},
    {mill, -4.3, -26., 7, 6, false},      {mill, 7.9, -39., 8, 5, true},
    {mill, 7.1, -45., 8, 6, false},
};
static_assert([] {
    int total = 0;
    for (auto row : rows)
        total += row.occupied;
    return total == Traffic::parkedCapacity;
}());

void populate(std::vector<Vehicle> &cars, const HeightMesh &ground,
              std::span<const RoadSpan> decks) {
    cars.clear();
    cars.reserve(Traffic::parkedCapacity);
    uint32_t state = 0xe9a4ff03u;
    auto sample = [&] {
        state = 1664525u * state + 1013904223u;
        return state * 0x1p-32;
    };
    constexpr int colors[] = {0, 0, 0, 1, 2, 3, 3, 4, 4, 5};
    for (auto row : rows) {
        V3 u{std::cos(row.lot.angle), std::sin(row.lot.angle), 0};
        V3 v = cross(zenith, u);
        int left = row.occupied;
        for (int i = 0; i < row.stalls; ++i) {
            if (sample() * (row.stalls - i) >= left)
                continue;
            --left;
            double depth = row.offset + .30 * (sample() - .5);
            double along = row.start + row.lot.pitch * i + .20 * (sample() - .5);
            Point p = row.lot.origin + u * along + v * depth;
            V3 f = unit(v + u * (.082 * (sample() - .5)));
            if (row.reverse != (sample() < .15))
                f = -f;
            auto type = sample() < .58 ? Vehicle::sedan : Vehicle::wagon;
            V3 color = paint[colors[size_t(sample() * std::size(colors))]];
            if (auto car = supported(p, f, type, false, color, 0., ground, decks))
                cars.push_back(*car);
        }
    }
}
} // namespace

void Traffic::build(const RoadNetwork &roads, const HeightMesh &ground) {
    populate(stationary, ground, roads.decks);
    // Metres along each lane from its low-Y end, free velocity in m/s.
    // Three bright vehicles resolve separately in the approach survey.
    lanes = {{{{}, 2760., 29.6, Vehicle::pickup, 3},
              {{}, 1173., 28.1, Vehicle::van, 0},
              {{}, 1719., -28.8, Vehicle::van, 4},
              {{}, 2121., -27.7, Vehicle::compact, 1}}};
    auto route = std::max_element(roads.lines.begin(), roads.lines.end(),
                                  [](auto &a, auto &b) { return span(a) < span(b); });
    if (route == roads.lines.end() || span(*route) < 2000.)
        return;
    std::vector<V3> centre;
    for (auto p : route->nodes)
        centre.push_back({p.x, p.y, std::clamp((p.radius - .36) * .5, 2.4, 3.64)});
    if (centre.front().y > centre.back().y)
        std::reverse(centre.begin(), centre.end());

    // The survey has 5 m chords. Smooth the steering path over a car's
    // look-ahead distance (sigma ~17 m), preserving the road endpoints.
    auto next = centre;
    for (int pass = 0; pass < 24; ++pass) {
        for (size_t j = 1; j + 1 < centre.size(); ++j)
            next[j] = .25 * (centre[j - 1] + centre[j] * 2. + centre[j + 1]);
        centre.swap(next);
    }
    for (size_t i = 0; i < lanes.size(); ++i) {
        auto &path = lanes[i].path;
        double stripe = (i % 2 + .5) * std::copysign(1., lanes[i].speed);
        for (size_t j = 0; j < centre.size(); ++j) {
            auto [x, y, spacing] = centre[j];
            V3 d = centre[std::min(j + 1, centre.size() - 1)] - centre[j ? j - 1 : 0];
            double offset = stripe * spacing;
            Point p = Point{x, y, 0} + unit(cross(d, zenith)) * offset;
            if (!path.empty() && norm2(p - path.back().centre) < .01)
                continue;
            double s = path.empty() ? 0. : path.back().station + length(p - path.back().centre);
            path.push_back({p, {}, s});
        }
        for (size_t j = 0; j < path.size(); ++j)
            path[j].tangent =
                unit(path[std::min(j + 1, path.size() - 1)].centre - path[j ? j - 1 : 0].centre);
    }
}

std::optional<Vehicle> Traffic::sample(const Lane &lane, int driver, double seconds,
                                       const HeightMesh &ground,
                                       std::span<const RoadSpan> decks) const {
    if (lane.path.empty() || driver < 0 || driver >= perLane || !std::isfinite(seconds))
        return {};
    // A sparse free-flow stream. Constant velocity per lane preserves the
    // headways through seeks and arbitrarily long flights. Re-enter only
    // at a survey boundary after driving the unmodelled connecting leg.
    constexpr double phase[perLane] = {0, .118, .293, .502, .708, .844};
    double extent = lane.path.back().station, cycle = extent + 360.;
    // One extra vehicle waits off the survey. On crossing the boundary
    // a slot gets the next vehicle in the stream. With six slots, a
    // seven-car rotation keeps each visible identity unique even when
    // different parts of the stream are on opposite sides of the wrap.
    constexpr int rotation = perLane + 1;
    double run =
        std::fmod(lane.start + lane.speed * seconds + phase[driver] * cycle, cycle * rotation);
    if (run < 0.)
        run += cycle * rotation;
    int trip = int(run / cycle);
    double s = run - trip * cycle;
    if (s < 4. || s > extent - 4.)
        return {};
    auto it = std::upper_bound(lane.path.begin(), lane.path.end(), s,
                               [](double dist, const Node &node) { return dist < node.station; });
    auto &a = it[-1], &b = *it;
    // Cubic Hermite with metre-valued arc coordinate and unit tangents.
    double ds = b.station - a.station, t = (s - a.station) / ds, u = 1. - t;
    Point p = a.centre + (b.centre - a.centre) * (t * t * (3. - 2. * t)) +
              (a.tangent * u - b.tangent * t) * (ds * t * u);
    V3 tangent = (b.centre - a.centre) * (6. * t * u / ds) + a.tangent * (u * (1. - 3. * t)) +
                 b.tangent * (t * (3. * t - 2.));
    V3 f = unit(tangent) * std::copysign(1., lane.speed);
    int car = (driver + trip) % rotation;
    auto type = car ? Vehicle::Body((lane.fleet + car) % Vehicle::types) : lane.lead;
    int finish =
        car ? 1 + (2 * car + lane.fleet + car / Vehicle::types) % (std::size(paint) - 1) : 0;
    bool crew = type == Vehicle::van && (lane.fleet + car) % 3 == 0;
    double wheel = std::remainder(std::abs(lane.speed) * seconds / Vehicle::size[type].radius, 2. * pi);
    return supported(p, f, type, crew, paint[finish], wheel, ground, decks);
}
} // namespace fly
