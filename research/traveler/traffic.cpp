#include "traffic.hpp"
#include "airfield_survey.hpp"
#include "read_pack.hpp"
#include <cstdio>
#include <stdexcept>

using namespace fly;

int main() {
    auto survey = AirfieldSurvey::load();
    RoadNetwork roads(readPack("assets/kerrville.roads.zst", 1u << 20), survey.coverDomain());
    HeightMesh ground;
    ground.build(survey.wide(), survey.local(), 220.f, .075f, roads.contacts());
    Traffic traffic;
    traffic.build(roads, ground);
    if (traffic.parked().size() != Traffic::parkedCapacity)
        throw std::runtime_error("Missing parking contacts");
    // Check the signed mineral boundary at the material grid's native pitch.
    auto pavement = [&](Point p) {
        auto [x, y, w, h] = survey.coverDomain();
        constexpr int n = AirfieldSurvey::coverSide;
        double u = (p.x - x) * n / w - .5, v = (p.y - y) * n / h - .5;
        if (!(u >= 0 && u < n - 1 && v >= 0 && v < n - 1))
            return false;
        int i = 4 * (int(v) * n + int(u)) + 2;
        auto *b = survey.materials.data() + i;
        double a = std::lerp(b[0], b[4], u - int(u));
        double c = std::lerp(b[4 * n], b[4 * n + 4], u - int(u));
        return std::lerp(a, c, v - int(v)) >= 127.5;
    };
    double bayGap = 1e5, error = 0;
    for (auto &car : traffic.parked()) {
        auto body = Vehicle::size[car.type];
        for (int x : {-1, 1})
            for (int y : {-1, 1}) {
                Point p = car.origin + car.axes.world({x * (body.halfWidth - .115),
                                                       y * body.halfBase, x * y * car.twist});
                if (!pavement(p))
                    throw std::runtime_error("Parked wheel off the lot");
                error = std::max(error, std::abs(p.z - ground.height(p.x, p.y)));
            }
        // Test conservative full body rectangles in plan.
        auto halfSpan = [](const Vehicle &v, V3 axis) {
            auto s = Vehicle::size[v.type];
            return s.halfWidth * std::abs(dot(v.axes.right, axis))
                   + s.halfLength * std::abs(dot(v.axes.forward, axis));
        };
        for (auto &other : traffic.parked()) {
            if (&other == &car)
                break;
            double gap = -1.e5;
            for (V3 axis : {car.axes.right, car.axes.forward, other.axes.right, other.axes.forward}) {
                axis.z = 0;
                axis = unit(axis);
                double clear = std::abs(dot(other.origin - car.origin, axis))
                               - halfSpan(car, axis) - halfSpan(other, axis);
                gap = std::max(gap, clear);
            }
            bayGap = std::min(bayGap, gap);
        }
    }
    std::printf("parked %zu min clearance %.3f m wheel error %.3f mm\n",
                traffic.parked().size(), bayGap, 1000 * error);
    if (bayGap < .12 || error > .01)
        throw std::runtime_error("Cars outside their bays or off the ground");

    double slip = 0, acceleration = 0, stroke = 0, clearance = 0, spacing = 1e5;
    int total = 0, elevated = 0;
    for (auto &lane : traffic.lanes) {
        std::optional<Vehicle> last;
        // Sample multiple trips plus a long free flight after a time jump.
        for (int i = 0; i < 9000; ++i) {
            double time = i / 20. + (i >= 8000 ? 86400. : 0.);
            auto car = traffic.sample(lane, 0, time, ground, roads.decks);
            if (car) {
                ++total;
                auto body = Vehicle::size[car->type];
                stroke = std::max(stroke, std::abs(car->twist));
                for (int x : {-1, 1})
                    for (int y : {-1, 1}) {
                        Point p =
                            car->origin + car->axes.world({x * (body.halfWidth - .115),
                                                           y * body.halfBase, x * y * car->twist});
                        double h = ground.height(p.x, p.y);
                        for (auto &deck : roads.decks) {
                            double top = deck.elevation(p.x, p.y, h);
                            elevated += top > h + .1;
                            h = top;
                        }
                        clearance = std::max(clearance, std::abs(p.z - h));
                    }
                if (last && i != 8000) {
                    V3 step = car->origin - last->origin;
                    slip = std::max(slip, std::abs(length(step) * 20 - std::abs(lane.speed)));
                    V3 delta = car->axes.forward - last->axes.forward;
                    acceleration = std::max(acceleration, std::hypot(delta.x, delta.y) * 20 *
                                                              std::abs(lane.speed));
                }
            }
            if (i % 20 == 0) {
                std::array<Vehicle, Traffic::perLane> fleet;
                int n = 0;
                for (int d = 0; d < traffic.perLane; ++d) {
                    auto other = traffic.sample(lane, d, time, ground, roads.decks);
                    if (!other)
                        continue;
                    for (int j = 0; j < n; ++j) {
                        spacing = std::min(spacing, length(other->origin - fleet[j].origin));
                        if (other->type == fleet[j].type &&
                            norm2(other->paint - fleet[j].paint) == 0.)
                            throw std::runtime_error("Repeated vehicle at a stream boundary");
                    }
                    fleet[n++] = *other;
                }
            }
            last = car;
        }
    }
    std::printf("samples %d deck contacts %d max speed error %.4f m/s turn %.3f m/s^2 "
                "stroke %.2f mm wheel error %.3f mm gap %.2f m\n",
                total, elevated, slip, acceleration, 1000 * stroke, 1000 * clearance, spacing);
    if (total < 30000 || elevated == 0 || slip > .15 || acceleration > 3. || stroke > .1 ||
        clearance > .01 || spacing < 300.)
        throw std::runtime_error("Road traffic lost support");
}
