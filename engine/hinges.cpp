#include "hinges.hpp"

namespace fly::wyvern {
namespace {
// The section coordinate normal to the wing is height on a wing or
// tailplane, and lateral displacement on the vertical stabilizer.
Section sample(Finish surface, double station) {
    if (surface == wing) {
        return wingSection(station);
    }
    if (surface == tailplane) {
        V3 d = horizontalTail(station);
        return {d.x, d.y, d.z, .098, 0., rad(-.8)};
    }
    V3 d = verticalTail(station);
    return {d.x, d.y, 0., d.z, 0., 0.};
}

struct Strip {
    Section section;
    double x, side, hinge;
    bool upright;

    double fillet{};

    // Blend the root extension into both skins of the fixed panel.
    // Keeping one surface avoids the intersecting cast-shadow layers
    // of an overlaid fairing. Leave the leading 30% unchanged.
    V3 point(double y, double z) const {
        if (fillet > 0.) {
            double q = std::max(0., ((section.leading - y) / section.chord() - .3) / .7);
            double extension = fillet * q * q;
            y -= extension;
            z += .19 * extension;
        }
        return upright ? V3{z, y, x} : V3{side * x, y, z};
    }

    static double flare(double x) {
        if (x >= 1.175) {
            return 0.;
        }
        // Continue tangent to the root under the fuselage
        // with zero span derivative at the centreline.
        if (x < .375) {
            x = .25 + x * x * x / (3. * .375 * .375);
        }
        return 1.4 * std::pow((1.175 - x) / .8, 2.4);
    }

    // Sample at an exact material station. The sign spans the thickness.
    double height(double y, double sign) const {
        auto &s = section;
        double t = std::clamp((s.leading - y) / s.chord(), 0., 1.);
        return s.level +
               s.chord() * (sign * halfThickness(t, s.thickness) + 4. * s.camber * t * (1. - t) +
                            (.3 - t) * std::tan(s.incidence));
    }
};

enum Plate { fixed, whole, upperBrake, lowerBrake };

// One span interval ends at the edge of a movable surface. Adjacent
// intervals have identical section samples at their common boundary.
// The gaps around the actual control are open, with a round leading
// edge fitting inside the stationary concave shroud.
struct Panel {
    Builder &b;
    Finish skin;
    double side;
    int frontCount, backCount;
    static constexpr double gap = .007;
    static constexpr double endGap = .006;

    Panel(Builder &builder, Finish finish, double sign, int fore, int aft)
        : b(builder), skin(finish), side(sign), frontCount(fore), backCount(aft) {}

    bool reverse() const { return side < 0. || skin == fin; }

    double cut(double station, const Hinge &h) const {
        auto s = sample(skin, station);
        return (s.leading - h.position(station) - gap * .5) / s.chord();
    }

    // The aft part of the upper skin is itself the airbrake. Its
    // underside and the landing flap are separate, closed surfaces.
    static double edge(const Strip &row, double y, bool top, Plate plate) {
        if ((plate == upperBrake && !top) || (plate == lowerBrake && top)) {
            double hi = row.height(y, 1.), lo = row.height(y, -1.);
            return hi - std::min((hi - lo) * .36, plate == upperBrake ? .008 : .009);
        }
        return row.height(y, top ? 1. : -1.);
    }

    void interval(double a, double z, int spans, double f0, double f1, const Hinge *line = nullptr,
                  int part = 0, bool brake = false, bool tip = false) const {
        auto station = [&](double v) {
            if (skin == wing && a == 0.) {
                // Land on the centre-panel loft stations and place an
                // exact row under the two hinge pins at the wing fold.
                double index = v * spans;
                if (index < 2.) {
                    return .17 * index;
                }
                if (index < 9.) {
                    return std::lerp(.34, .85, (index - 2.) / 7.);
                }
                if (index < 15.) {
                    return .85 + .075 * (index - 9.);
                }
                if (index < 22.) {
                    return std::lerp(1.30, 2.65, (index - 15.) / 7.);
                }
                return std::lerp(2.65, z, index - 22.);
            }
            return std::lerp(a, z, tip ? v * (2. - v) : v);
        };
        auto strip = [&](double v, bool moving) {
            double x = station(v);
            if (moving) {
                x += endGap * (1. - 2. * v);
            }
            auto s = sample(skin, x);
            double hinge = line ? line->position(x) + (moving ? -.5 : .5) * gap
                                : s.leading - s.chord() * std::lerp(f0, f1, v);
            return Strip{s, x, side, hinge, skin == fin, skin == wing ? Strip::flare(x) : 0.};
        };

        // One differentiable patch around the nose. A quadratic
        // parameter near the leading edge resolves its finite radius.
        b.patch(
            skin, frontCount, spans,
            [&](double u, double v) {
                auto row = strip(v, false);
                double q = 1. - 2. * u;
                double y = std::lerp(row.section.leading, row.hinge, q * q * (1.59 - .59 * q * q));
                return row.point(y, row.height(y, std::copysign(1., q)));
            },
            !reverse());

        auto closingRib = [&](int direction, Plate plate, bool moving) {
            auto row = strip(direction > 0 ? 1. : 0., moving);
            b.detail = 3;
            b.patch(
                paint, backCount, 1,
                [&](double u, double v) {
                    double y = std::lerp(row.section.trailing, row.hinge, u);
                    return row.point(
                        y, std::lerp(edge(row, y, false, plate), edge(row, y, true, plate), v));
                },
                reverse() != (direction < 0));
            b.detail = 0;
        };
        auto round = [&](bool moving, Plate plate) {
            auto rim = [&](double v, double theta, double depth) {
                auto row = strip(v, moving);
                double lo = edge(row, row.hinge, false, plate),
                       hi = edge(row, row.hinge, true, plate);
                double r = .5 * (hi - lo);
                double h = r * (moving ? .89 : 1.04);
                if (plate == upperBrake) {
                    h = .0015;
                }
                return row.point(row.hinge + h * std::sin(theta) * depth,
                                 .5 * (hi + lo) + r * std::cos(theta));
            };
            b.detail = moving ? 3 : 8;
            int samples = plate == upperBrake ? 2 : 8;
            b.patch(
                paint, samples, spans, [&](double u, double v) { return rim(v, u * pi, 1.); },
                reverse() != moving);
            // A fan anchored at the first rim sample gives exactly one
            // straight edge against the closing rib. Subdividing the
            // diameter independently would leave a row of T junctions.
            for (int end : {0, 1}) {
                uint32_t first = b.vertices.size();
                bool flip = reverse() != ((end != 0) == moving);
                V3 outward =
                    (skin == fin ? zenith : east * side) * (((end != 0) == moving) ? 1. : -1.);
                for (int i = 0; i <= samples; ++i) {
                    V3 p = rim(end, double(i) / samples * pi, 1.);
                    b.vertices.push_back(
                        {pack(p, paint), pack(outward, b.occlusion), {0, 0, b.part, b.detail}});
                    if (i > 1) {
                        uint32_t k = first + i;
                        b.indices.insert(b.indices.end(),
                                         {first, flip ? k : k - 1, flip ? k - 1 : k});
                    }
                }
            }
            b.detail = 0;
        };
        auto after = [&](Plate plate, int id) {
            bool moving = plate != fixed;
            b.part = float(id);
            for (bool top : {false, true}) {
                bool exterior = (top ? plate != lowerBrake : plate != upperBrake);
                b.detail = exterior ? (top ? 1 : -1) : 3;
                b.patch(
                    exterior ? skin : paint, backCount, spans,
                    [&](double u, double v) {
                        auto row = strip(v, moving);
                        double y = std::lerp(row.section.trailing, row.hinge, u);
                        return row.point(y, edge(row, y, top, plate));
                    },
                    reverse() != top);
            }
            b.detail = 0;
            for (int direction : {-1, 1}) {
                if (!moving && ((a == 0. && direction < 0) || (tip && direction > 0))) {
                    continue;
                }
                closingRib(direction, plate, moving);
            }
            if (moving) {
                round(true, plate);
            }
            b.part = 0;
        };
        if (line) {
            round(false, whole);
        }
        if (brake) {
            after(upperBrake, part);
            after(lowerBrake, part + 2);
        } else {
            after(line ? whole : fixed, part);
        }
    }
};
} // namespace

void mainPanel(Builder &b, double side) {
    Panel wingPanel{b, wing, side, 44, 8};
    double b0 = wingPanel.cut(brakeLower.start, brakeLower);
    double b1 = wingPanel.cut(brakeLower.end, brakeLower);
    double a0 = wingPanel.cut(aileron.start, aileron);
    double a1 = wingPanel.cut(aileron.end, aileron);
    wingPanel.interval(0., brakeLower.start, 23, .8, b0);
    wingPanel.interval(brakeLower.start, brakeLower.end, 7, 0., 0., &brakeLower, side < 0 ? 15 : 16,
                       true);
    wingPanel.interval(brakeLower.end, aileron.start, 1, b1, a0);
    wingPanel.interval(aileron.start, aileron.end, 15, 0., 0., &aileron, side < 0 ? 10 : 11);
    wingPanel.interval(aileron.end, span * .5, 19, a1, .69, nullptr, 0, false, true);
}

void stabilizer(Builder &b, double side) {
    Panel tailPanel{b, tailplane, side, 26, 6};
    double a = tailPanel.cut(elevator.start, elevator);
    double z = tailPanel.cut(elevator.end, elevator);
    tailPanel.interval(0., elevator.start, 2, a, a);
    tailPanel.interval(elevator.start, elevator.end, 16, 0., 0., &elevator, side < 0 ? 12 : 13);
    tailPanel.interval(elevator.end, 3.063, 13, z, .68, nullptr, 0, false, true);
}

void verticalFin(Builder &b) {
    Panel finPanel{b, fin, 1., 28, 6};
    double a = finPanel.cut(rudder.start, rudder);
    double z = finPanel.cut(rudder.end, rudder);
    finPanel.interval(.04, rudder.start, 11, .76, a);
    finPanel.interval(rudder.start, rudder.end, 19, 0., 0., &rudder, 14);
    finPanel.interval(rudder.end, finTip, 19, z, .67, nullptr, 0, false, true);
}
} // namespace fly::wyvern
