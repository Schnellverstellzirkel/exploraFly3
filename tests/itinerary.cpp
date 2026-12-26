#include "../research/itinerary/sweep.hpp"
#include "handling.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <string>
using namespace fly;
using namespace fly::itinerary;
using namespace fly::itinerary::verify;

namespace {
struct Checks {
    double centre = 1.e30, corridor = 1.e30, reserve = 1.e30, cloud = 1.e30, chord = 1.e30;
    double vMin = 1.e30, vMax{}, peakBank{}, drift{};
    double minLoad = 1.e30, maxLoad = -1.e30;
    int runs{};
};

void sample(const Route &r, const Terrain &field, Point centre, double start, double strength,
            Checks &out, bool report) {
    Flight sim(field, r, start, strength);
    Sweep box;
    auto &a = sim.a;
    require(length(a.location - centre - r.offset) < 1.e-8, "Incorrect initial position");
    require(std::abs(a.speed - 125.) < 1e-8, "Launch speed changed");
    for (;;) {
        auto p = a.location;
        box.add(p);
        require(std::isfinite(a.speed) && std::isfinite(a.load), "Non-finite flight state");
        require(a.separation == 0., "Launch entered separated flow");
        if (sim.tick <= duration) {
            out.centre = std::min(out.centre, p.z - field.ground(p));
            out.cloud = std::min(out.cloud, r.base - p.z);
            out.vMin = std::min(out.vMin, a.speed);
            out.vMax = std::max(out.vMax, a.speed);
            out.minLoad = std::min(out.minLoad, a.load);
            out.maxLoad = std::max(out.maxLoad, a.load);
            auto axes = a.pose.axes();
            out.peakBank = std::max(out.peakBank, std::abs(std::atan2(-axes.right.z, axes.up.z)));
        }
        if (sim.tick > 0 && sim.tick % batch == 0) {
            double &bound = sim.tick <= duration ? out.corridor : out.reserve;
            bound = std::min(bound, box.clearance(field, 50.));
            box = {};
            box.add(p);
        }
        if (sim.tick > 0 && sim.tick <= duration && sim.tick % leg == 0) {
            V3 q = p - centre;
            V3 mark = r.waypoints[sim.tick / leg - 1].offset();
            if (strength == 1.) {
                out.drift = std::max(out.drift, length(q - mark));
            }
            if (report) {
                std::printf(" {%.0f, %.0f, %.0f},", q.x, q.y, q.z);
            }
        }
        if (sim.tick == duration + extra) {
            break;
        }
        sim.step();
    }
    ++out.runs;
}

// Even a straight line between rounded markers may cut inside a banked
// path. Cover the full chord using short swept intervals too.
double polyline(const Route &r, const Terrain &field) {
    auto centre = r.position(field).value() - r.offset;
    V3 previous = r.offset;
    double bound = 1.e30;
    for (auto &marker : r.waypoints) {
        V3 next = marker.offset();
        int steps = int(std::ceil(length(next - previous) / gridStep));
        require(steps > 0 && steps < 300, "Invalid waypoint spacing");
        Point a = centre + previous;
        for (int i = 1; i <= steps; ++i) {
            Point b = centre + previous + (next - previous) * (double(i) / steps);
            Sweep box;
            box.add(a);
            box.add(b);
            bound = std::min(bound, box.clearance(field, 50.));
            a = b;
        }
        previous = next;
    }
    return bound;
}

// An offline check of the steering cues in the route guide. Emulate a
// single manual key press with the default keyboard pressure curve.
void turns(const Terrain &field) {
    struct Press {
        std::string_view name;
        int second, signedTicks, end;
    };

    for (auto key : {Press{"Geiranger bend", 72, 157, 95}, Press{"Green River", 60, -72, 88},
                     Press{"Oldevatnet", 63, -108, 88}}) {
        auto it = std::find_if(routes.begin(), routes.end(),
                               [&](const Route &r) { return r.name == key.name; });
        require(it != routes.end(), "Missing steering example");
        int runs = 0;
        double low = 1.e30, peak = 0.;
        for (double t : epochs) {
            Flight neutral(field, *it, t);
            while (neutral.tick < (key.second - 1) * rate) {
                neutral.step();
            }
            for (int sec : {key.second - 1, key.second, key.second + 1}) {
                for (int ticks : {key.signedTicks - 6, key.signedTicks, key.signedTicks + 6}) {
                    Flight f = neutral;
                    Handling keys;
                    Sweep box;
                    box.add(f.a.location);
                    while (f.tick < key.end * rate) {
                        int elapsed = f.tick - sec * rate;
                        bool held = elapsed >= 0 && elapsed < std::abs(ticks);
                        double roll = held ? std::copysign(1., ticks) : 0.;
                        // Devices::sample enables the live control response.
                        f.step(keys.update({0, roll, 0}, {.agile = true}));
                        require(f.a.separation == 0., "Separated flow during manual turn");
                        peak = std::max(peak, f.a.load);
                        box.add(f.a.location);
                        if (f.tick % batch == 0) {
                            low = std::min(low, box.clearance(field, 50.));
                            box = {};
                            box.add(f.a.location);
                        }
                    }
                    ++runs;
                }
            }
        }
        std::printf("%-20.*s %d turns · box %.1f m · %.2f g peak through %d s\n",
                    int(key.name.size()), key.name.data(), runs, low, peak, key.end);
        require(low >= 60., "Manual turn clearance too low");
    }
}

enum class Mode { smoke, waypoints, extended, atlas, phases, turns };

Mode modeFor(std::string_view flag) {
    if (flag == "--waypoints") {
        return Mode::waypoints;
    }
    if (flag == "--extended") {
        return Mode::extended;
    }
    if (flag == "--atlas") {
        return Mode::atlas;
    }
    if (flag == "--phases") {
        return Mode::phases;
    }
    if (flag == "--turns") {
        return Mode::turns;
    }
    throw std::invalid_argument("Try --waypoints, --atlas, --extended, --turns or --phases NUMBER");
}

bool check(const Route &r, Terrain &field, Mode mode) {
    std::printf("%-20.*s", int(r.name.size()), r.name.data());
    Point nominal = atlasCentre(r.region);
    Checks c;
    sample(r, field, nominal, 0., 1., c, mode == Mode::waypoints);
    if (mode == Mode::waypoints) {
        std::puts("");
        return true;
    }
    double drift = c.drift;
    c.chord = polyline(r, field);
    sample(r, field, nominal, 0., 0., c, false);
    auto later = [&](Point centre) {
        if (mode == Mode::smoke) {
            return;
        }
        if (mode == Mode::phases) {
            // Sixty-four neutral starts over six game hours at this route's
            // atlas coordinates. Time zero was tested above.
            for (int i = 1; i < phases; ++i) {
                sample(r, field, centre, i * phaseSeconds, 1., c, false);
            }
            return;
        }
        for (size_t i = 1; i < epochs.size(); ++i) {
            sample(r, field, centre, epochs[i], 1., c, false);
        }
    };
    later(nominal);
    if (mode != Mode::atlas && mode != Mode::phases && norm2(nominal - Point{}) > 0.) {
        Point original = field.origin;
        field.origin = {-regionWidth / 2, -regionWidth / 2, 0};
        sample(r, field, {}, 0., 1., c, false);
        later({});
        field.origin = original;
    }
    bool pass = c.centre >= 60 && c.corridor >= 60 && c.reserve >= 60 && c.chord >= 60 &&
                drift <= 1 && c.drift <= 125 && c.vMin >= 110 && c.vMax <= 140 && c.cloud > 150 &&
                c.peakBank < rad(45);
    std::printf(" %2d trials · AGL %5.1f · box %5.1f · extra %5.1f · chord %5.1f · drift "
                "%.1f/%5.1f · base %5.1f m · %.1f–%.1f m/s · %.1f° · %.2f–%.2f g %s\n",
                c.runs, c.centre, c.corridor, c.reserve, c.chord, drift, c.drift, c.cloud, c.vMin,
                c.vMax, deg(c.peakBank), c.minLoad, c.maxLoad, pass ? "" : "FAIL");
    return pass;
}

void atlasCheck() {
    Terrain atlas;
    atlas.width = 3 * gridSide;
    atlas.height = 2 * gridSide;
    atlas.origin = {-1.5 * regionWidth, -1.5 * regionWidth, 0};
    constexpr Region order[]{Region::skye,   Region::olden, Region::canyon,
                             Region::tundra, Region::fjord, Region::dunes};
    for (unsigned i = 0; i < 6; ++i) {
        atlas.regions.set(i % 3, i / 3, order[i]);
    }
    Terrain empty;
    Terrain independent;
    independent.height = independent.width = gridSide;
    independent.surveyPath = "alternate.veg";
    Terrain sparse;
    sparse.width = sparse.height = 4 * gridSide;
    sparse.origin = {-123456.75, 789.125, 0};
    for (unsigned i = 0; i < 16; ++i) {
        sparse.regions.set(i % 4, i / 4, Region::sea);
    }
    for (const Route &r : routes) {
        require(!r.name.empty() &&
                    std::count_if(routes.begin(), routes.end(),
                                  [&](const Route &other) { return other.name == r.name; }) == 1,
                "Duplicate or empty route name");
        auto p = r.position(atlas);
        require(p && length(*p - atlasCentre(r.region) - r.offset) < 1.e-8,
                "Atlas translation error");
        require(!r.position(empty), "Matched an empty atlas");
        require(!r.position(sparse), "Matched an empty tile");
        require(!r.position(independent), "Matched an independent survey");
        for (unsigned i = 0; i < 16; ++i) {
            unsigned x = i % 4, y = i / 4;
            sparse.regions.set(x, y, r.region);
            Point centre = sparse.origin + V3{(x + .5) * regionWidth, (y + .5) * regionWidth, 0};
            auto where = r.position(sparse);
            require(where && length(*where - centre - r.offset) < 1.e-8,
                    "Sparse translation error");
            sparse.regions.set(x, y, Region::sea);
        }
        require(r.cover >= 0 && r.cover <= 1 && r.sun().z > 0 &&
                    std::abs(norm2(r.sun()) - 1) < 1.e-12,
                "Invalid daylight or cloud preset");
    }
}
} // namespace

int main(int argc, char **argv) try {
    atlasCheck();
    Mode mode = argc >= 2 ? modeFor(argv[1]) : Mode::smoke;
    if (mode == Mode::phases) {
        require(argc == 3, "Use --phases NUMBER, numbering starts at one");
        unsigned id{};
        std::string_view arg = argv[2];
        auto end = arg.data() + arg.size();
        auto [p, ec] = std::from_chars(arg.data(), end, id);
        require(ec == std::errc{} && p == end && id > 0 && id <= routes.size(),
                "Invalid route number");
        const Route &r = routes[id - 1];
        Terrain field;
        std::string path = "assets/" + std::string(filenames[unsigned(r.region)]);
        const char *map = path.c_str();
        field.load({&map, 1}, 1, atlasCentre(r.region));
        return check(r, field, mode) ? 0 : 1;
    }
    require(argc <= 2, "Use one mode at a time");
    bool valid = true;
    if (mode == Mode::turns) {
        Terrain field;
        loadGameAtlas(field);
        turns(field);
        return 0;
    }
    if (mode == Mode::atlas) {
        Terrain field;
        loadGameAtlas(field);
        for (Region id : layout) {
            require(std::count_if(routes.begin(), routes.end(),
                                  [=](const Route &r) { return r.region == id; }) == 2,
                    "Expected two starts per game region");
        }
        for (const Route &r : routes) {
            valid &= check(r, field, mode);
        }
        return valid ? 0 : 1;
    }
    for (unsigned id = 0; id < filenames.size(); ++id) {
        Region region = Region(id);
        if (std::none_of(routes.begin(), routes.end(),
                         [&](const Route &r) { return r.region == region; })) {
            continue;
        }
        Terrain field;
        std::string path = "assets/" + std::string(filenames[id]);
        const char *map = path.c_str();
        field.load({&map, 1}, 1, atlasCentre(region));
        for (const Route &r : routes) {
            if (r.region != region) {
                require(!r.position(field), "Wrong single-region match");
                continue;
            }
            valid &= check(r, field, mode);
        }
    }
    return valid ? 0 : 1;
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
