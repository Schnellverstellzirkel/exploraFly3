#include "contact.hull.hpp"
#include "hinges.hpp"
#include "sweep.hpp"
#include <cassert>

namespace fly::contact {
namespace {
struct Builder {
    Hull &out;
    Piece *piece{};
    V3 low{}, high{}, hullLow{}, hullHigh{};

    void begin(Part part, int joint = 0) {
        assert(out.pieceCount < int(out.pieces.size()));
        piece = &out.pieces[out.pieceCount++];
        *piece = {uint16_t(out.vertexCount),
                  uint16_t(out.faceCount),
                  0,
                  0,
                  uint8_t(joint),
                  part,
                  false,
                  {},
                  {},
                  0.,
                  0.};
    }

    void end() {
        piece->centre = (high + low) * .5;
        piece->extent = (high - low) * .5;
        // A hinged vertex traces a circle in a plane normal to the
        // hinge axis. Bound the full circle, including between commands.
        Hinge h(piece->joint);
        using wyvern::sweepStart, wyvern::sweepEnd, wyvern::sweepDegrees, wyvern::sweepPivotX,
            wyvern::sweepPivotY;
        bool sweeps =
            piece->part == Part::wing && std::max(std::abs(low.x), std::abs(high.x)) > sweepStart;
        piece->blend = sweeps && std::min(std::abs(low.x), std::abs(high.x)) < sweepEnd &&
                       piece->joint != 10 && piece->joint != 11;
        V3 arm = h.pivot - h.axis * dot(h.axis, h.pivot);
        V3 plane{length(cross(h.axis, east)), length(cross(h.axis, north)),
                 length(cross(h.axis, zenith))};
        for (int i = 0; i < piece->count; ++i) {
            V3 v = out.vertices[piece->vertexStart + i].position();
            V3 centre = v, range{};
            double radius2 = norm2(v);
            if (piece->joint) {
                double height = dot(h.axis, v);
                centre = arm + h.axis * height;
                double r = length(v - centre);
                range = plane * r;
                double d = length(arm) + r;
                radius2 = height * height + d * d;
                piece->reach = std::max(piece->reach, r);
            }
            if (sweeps) {
                // A z-axis rotation preserves squared distance to the
                // pivot. Only the pivot dot displacement can alter
                // squared distance to the aircraft origin.
                constexpr double turn = rad(sweepDegrees);
                double x = std::abs(std::abs(centre.x) - sweepPivotX) + range.x;
                double y = std::abs(centre.y - sweepPivotY) + range.y;
                piece->sweepRadius = std::max(piece->sweepRadius, x * x + y * y);
                double dx = turn * (y + .5 * turn * x);
                double dy = turn * (x + .5 * turn * y);
                radius2 += 2. * (sweepPivotX * dx + sweepPivotY * dy);
                range += V3{dx, dy, 0.};
            }
            piece->radius = std::max(piece->radius, radius2);
            V3 a = centre - range, b = centre + range;
            hullLow = {std::min(hullLow.x, a.x), std::min(hullLow.y, a.y),
                       std::min(hullLow.z, a.z)};
            hullHigh = {std::max(hullHigh.x, b.x), std::max(hullHigh.y, b.y),
                        std::max(hullHigh.z, b.z)};
        }
        piece->radius = std::sqrt(piece->radius);
        piece->sweepRadius = std::sqrt(piece->sweepRadius);
        assert(piece->radius <= Hull::radius);
    }

    int add(V3 p) {
        assert(out.vertexCount < int(out.vertices.size()) && piece->count < Hull::pieceLimit);
        auto &v = out.vertices[out.vertexCount++];
        v = {float(p.x), float(p.y), float(p.z)};
        p = v.position();
        if (!piece->count) {
            low = high = p;
        } else {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        return piece->count++;
    }

    void face(int a, int b, int c) {
        assert(out.faceCount < int(out.faces.size()) && std::max({a, b, c}) < piece->count);
        const auto *v = out.vertices.data() + piece->vertexStart;
        V3 e = v[b].position() - v[a].position(), f = v[c].position() - v[a].position();
        if (norm2(cross(e, f)) > 1.e-18) {
            out.faces[out.faceCount++] = {uint8_t(a), uint8_t(b), uint8_t(c)};
            ++piece->faces;
        }
    }

    // Join successive sections and close the two ends of the piece.
    template <int n, class Section>
    void loft(std::initializer_list<double> stations, Section section) {
        int base = piece->count;
        for (double u : stations) {
            int row = piece->count;
            for (int j = 0; j < n; ++j) {
                add(section(u, j));
            }
            if (row == base) {
                continue;
            }
            for (int j = 0; j < n; ++j) {
                int a = row + j, b = row + (j + 1) % n;
                face(a, b, b - n);
                face(a, b - n, a - n);
            }
        }
        for (int i = 1; i < n - 1; ++i) {
            int row = piece->count - n;
            face(base, base + i, base + i + 1);
            face(row, row + i, row + i + 1);
        }
    }

    void body() {
        begin(Part::fuselage);
        loft<16>(
            {wyvern::tail, -6.83, -6.10, -4.45, -2.65, -1.32, -.17, 1.35, 2.52, 3.68, 3.91, 4.059},
            [](double y, int i) {
                V3 d = wyvern::hullSection(y);
                double phi = 2 * pi * i / 16;
                return V3{d.x * std::sin(phi), y, .5 * (d.y + d.z + (d.z - d.y) * std::cos(phi))};
            });
        end();
        begin(Part::fuselage);
        loft<12>({4.02, 4.19, 4.54, 4.991, 5.4, 5.65, wyvern::nose}, [](double y, int i) {
            double t = (y - 4.991) / (wyvern::nose - 4.991);
            double radius = y < 4.1    ? .63
                            : y < 4.4  ? .50
                            : y < 4.99 ? .486
                                       : .437 * std::sqrt(std::max(0., 1 - t * t));
            double phi = 2 * pi * i / 12;
            return V3{radius * std::sin(phi), y, radius * std::cos(phi)};
        });
        end();
        begin(Part::canopy);
        loft<7>({-1.58, -.81, -.17, .06, .36, .78, 1.15},
                [](double y, int i) { return wyvern::hoodPoint(i / 6., y); });
        end();
        // The stowed arrester hook extends below the tapering stern far
        // enough to be the first part to touch at a nose-up attitude.
        begin(Part::fuselage);
        constexpr double throat = -6.884, radius = .074;
        auto axis = [](double y) { return V3{0, y, wyvern::hullSection(y).y - .016}; };
        loft<6>({-5.503, -6.10, -6.55, throat}, [&](double y, int i) {
            double a = 2 * pi * i / 6;
            return axis(y) + V3{.041 * std::sin(a), 0., .035 * std::cos(a)};
        });
        auto inward = [](double a) { return V3{0., std::sin(a), -std::cos(a)}; };
        V3 centre = axis(throat) + inward(-.53) * radius;
        loft<6>({-.53, .31, 1.1, 1.9, 2.7, 3.41}, [&](double a, int i) {
            double v = (a + .53) / 3.94, s = 1. - .56 * v * v, phi = 2 * pi * i / 6;
            return centre + inward(a) * (.038 * s * std::cos(phi) - radius) +
                   east * (.045 * s * std::sin(phi));
        });
        end();
    }

    void rotor(double y) {
        // Full swept disk of a running propeller. A blade's chord and
        // small tip sweep make a finite envelope about its nominal plane.
        begin(Part::propeller);
        constexpr int count = 48;
        for (int i = 0; i < count; ++i) {
            double phi = 2 * pi * i / count;
            double radius = std::hypot(wyvern::propRadius, .067);
            add({radius * std::sin(phi), y, radius * std::cos(phi)});
        }
        for (double hand : {-1., 1.}) {
            double s = hand < 0 ? 1. : .84;
            int centre = add({0, y + hand * .17 * s, 0});
            for (int i = 0; i < count; i += 2) {
                double phi = 2 * pi * i / count;
                add({1.88 * std::sin(phi), y + hand * .035 * s, 1.88 * std::cos(phi)});
            }
            for (int i = 0; i < count; i += 2) {
                int j = (i + 2) % count;
                int a = centre + 1 + i / 2, b = centre + 1 + j / 2;
                face(centre, a, b);
                face(a, i, i + 1);
                face(a, i + 1, b);
                face(b, i + 1, j);
            }
        }
        end();
    }

    static wyvern::Section profile(Part part, double x) {
        if (part == Part::wing) {
            return wyvern::wingSection(x);
        }
        if (part == Part::fin) {
            auto d = wyvern::verticalTail(x);
            return {d.x, d.y, 0., d.z, 0., 0.};
        }
        auto d = wyvern::horizontalTail(x);
        return {d.x, d.y, d.z, .098, 0., rad(-.8)};
    }

    // Split the broad panels at the same hinge lines as the render mesh.
    // The wedge-shaped control surfaces have their own transforms.
    void panel(Part part, double side, std::initializer_list<double> xs,
               const wyvern::Hinge *hinge = nullptr, int joint = 0, bool fillet = false) {
        auto vertex = [&](double x, double fraction, double face) {
            auto s = profile(part, x);
            if (fillet) {
                double root = std::clamp((1.175 - x) / .8, 0., 1.);
                s.trailing -= 1.4 * std::pow(root, 2.4);
                s.leading -= .42 * root;
                s.thickness += .021 * root;
            }
            double t = hinge ? (s.leading - hinge->position(x)) / s.chord() : 1.;
            double f = joint ? std::lerp(t, 1., fraction) : fraction * t;
            double y = s.leading - s.chord() * f;
            double upper = 4 * s.camber * f * (1. - f) + (.3 - f) * std::tan(s.incidence);
            double thickness = wyvern::halfThickness(f, s.thickness);
            double z = s.level + s.chord() * (upper + face * thickness);
            if ((joint == 15 || joint == 16) && face < 0.) {
                z = s.level + s.chord() * (upper + thickness) -
                    std::min(.008, .72 * s.chord() * thickness);
            } else if (joint >= 17 && face > 0.) {
                z -= std::min(.009, .72 * s.chord() * thickness);
            }
            return part == Part::fin ? V3{z, y, x} : V3{side * x, y, z};
        };
        if (joint) {
            begin(part, joint);
            // Closed trailing edges share a single vertex between
            // the two surfaces, including articulated panels.
            loft<3>(xs,
                    [&](double x, int i) { return vertex(x, i == 1 ? 1. : 0., i < 2 ? 1. : -1.); });
            end();
        } else if (!hinge) {
            loft<8>(xs, [&](double x, int i) {
                constexpr double chord[]{0., .053, .29, .64, 1., .64, .29, .053};
                return vertex(x, chord[i], i < 5 ? 1. : -1.);
            });
        } else {
            loft<9>(xs, [&](double x, int i) {
                constexpr double chord[]{0., .053, .29, .64, 1., 1., .64, .29, .053};
                return vertex(x, chord[i], i < 5 ? 1. : -1.);
            });
        }
    }

    void surfaces(double side) {
        using namespace wyvern;
        int offset = side < 0 ? 0 : 1;
        begin(Part::wing);
        panel(Part::wing, side, {.375, .575, .85, 1.175}, nullptr, 0, true);
        panel(Part::wing, side, {0., 1.30, brakeLower.start});
        end();
        begin(Part::wing);
        // Keep all span stations aligned to the seven strips
        // of the render mesh through the sweep transition.
        constexpr auto spanAt = [](int i) {
            return std::lerp(brakeLower.start, brakeLower.end, i / 7.);
        };
        auto transition = {spanAt(0), spanAt(1), spanAt(2), spanAt(3),
                           spanAt(4), spanAt(5), spanAt(6), spanAt(7)};
        panel(Part::wing, side, transition, &brakeLower);
        panel(Part::wing, side, {brakeLower.end, aileron.start});
        end();
        begin(Part::wing);
        panel(Part::wing, side, {aileron.start, 5.60, aileron.end}, &aileron);
        panel(Part::wing, side, {aileron.end, 6.4, 6.51, 6.62, 6.66, 6.69, span * .5});
        // The small aft-facing lamp stands proud of the trailing edge.
        V3 lamp = wingSection(6.43).point(side * 6.43, 1.);
        loft<4>({-.13, .024, .038}, [&](double d, int i) {
            double a = .5 * pi * i, r = d < .038 ? .018 : 0.;
            return lamp + V3{r * std::sin(a), -d, r * std::cos(a)};
        });
        end();
        // The leading-edge oil cooler conforms to the lower body shoulder.
        // Use the rolled outer collar, omitting the recessed interior.
        begin(Part::wing);

        struct Collar {
            double y, width, lift, height, flare;
        };

        constexpr Collar rim[]{{.89, .100, .067, .071, 0.},
                               {1.47, .257, .134, .161, .073},
                               {2.108, .198, .099, .123, .046},
                               {2.456, .136, .072, .070, 0.}};
        loft<8>({0, 1, 2, 3}, [&](double station, int i) {
            auto d = rim[int(station)];
            V3 h = hullSection(d.y);
            double r = (h.z - h.y) * .5, a = i * (2 * pi / 8), t = std::sin(a);
            double b = rad(-37.5) + t * (d.width + d.flare * std::max(t, 0.));
            double c = side * std::cos(b), s = std::sin(b);
            return V3{c * h.x, d.y, .5 * (h.z + h.y) + r * s} +
                   unit({c / h.x, 0., s / r}) * (d.lift + std::cos(a) * d.height);
        });
        end();
        if (side < 0.) {
            begin(Part::wing);
            // The port pressure head hangs 22 cm below the wing.
            constexpr double x = -4.76, y = -.034;
            auto section = wingSection(x);
            double t = (section.leading - y) / section.chord();
            double z = section.level + section.chord() * (4 * section.camber * t * (1. - t) +
                                                          (.3 - t) * std::tan(section.incidence) -
                                                          halfThickness(t, section.thickness));
            V3 p{x, y, z}, stem = unit({0., .078, -1.});
            loft<4>({0, .208}, [&](double d, int i) {
                double a = .5 * pi * i, r = d == 0 ? .032 : .014;
                return p + stem * d + V3{r * std::sin(a), r * std::cos(a), 0.};
            });
            p += stem * .208;
            loft<4>({-.037, .10, .279}, [&](double d, int i) {
                double a = .5 * pi * i, r = d > .10 ? .008 : .019;
                return p + V3{r * std::sin(a), d, r * std::cos(a)};
            });
            end();
        }
        panel(Part::wing, side, transition, &brakeUpper, 15 + offset);
        panel(Part::wing, side, transition, &brakeLower, 17 + offset);
        panel(Part::wing, side, {aileron.start, 5.60, aileron.end}, &aileron, 10 + offset);
        begin(Part::stabilizer);
        panel(Part::stabilizer, side, {0., elevator.start});
        panel(Part::stabilizer, side, {elevator.start, 1.45, 2.2, 2.68, elevator.end}, &elevator);
        panel(Part::stabilizer, side, {elevator.end, 2.89, 3.01, 3.056, 3.063});
        end();
        panel(Part::stabilizer, side, {elevator.start, 1.45, 2.2, 2.68, elevator.end}, &elevator,
              12 + offset);
        begin(Part::finlet);
        // The small skewed fins are thinner than 4 cm.
        constexpr V3 rows[]{{-.51, -5.924, -6.368},
                            {.13, -5.761, -6.386},
                            {.58, -5.855, -6.384},
                            {.696, -5.96, -6.37},
                            {.716, -6.177, -6.18}};
        for (auto row : rows) {
            double x = side * (2.18 - .17 * row.x);
            int i = add({x, row.y, .52 + row.x});
            add({x, row.z, .52 + row.x});
            if (i) {
                face(i - 2, i - 1, i);
                face(i - 1, i, i + 1);
            }
        }
        end();
    }

    void fin() {
        using namespace wyvern;
        begin(Part::fin);
        panel(Part::fin, 1., {.04, .709, rudder.start});
        panel(Part::fin, 1., {rudder.start, .80, 1.02, 1.45, 2.1152, rudder.end}, &rudder);
        panel(Part::fin, 1., {rudder.end, 2.6731, 2.9735, 3.171, 3.2525, 3.2675, finTip});
        end();
        panel(Part::fin, 1., {rudder.start, .80, 1.02, 1.45, 2.1152, rudder.end}, &rudder, 14);
    }
};
} // namespace

Hull::Hull() {
    Builder b{*this};
    b.body();
    b.rotor(wyvern::frontRotor);
    b.rotor(wyvern::rearRotor);
    for (double side : {-1., 1.}) {
        b.surfaces(side);
    }
    b.fin();
    V3 a = b.hullLow, z = b.hullHigh;
    centre = (a + z) * .5;
    extent = (z - a) * .5;
}

const Hull &shell() {
    static const Hull body;
    return body;
}

Hinge::Hinge(int id) : joint(id) {
    if (!id) {
        return;
    }
    if (id == 14) {
        auto h = wyvern::rudder;
        pivot = {0, h.y, h.start};
        axis = unit({0, h.sweep, 1});
    } else {
        const auto &h = id <= 11   ? wyvern::aileron
                        : id <= 13 ? wyvern::elevator
                        : id <= 16 ? wyvern::brakeUpper
                                   : wyvern::brakeLower;
        double side = (id == 10 || id == 12 || id == 15 || id == 17) ? -1. : 1.;
        pivot = {side * h.start, h.y, h.z};
        axis = unit({1, side * h.sweep, side * h.rise});
    }
}

double Hinge::angle(const Pilot &p) const {
    if (!joint) {
        return 0.;
    }
    if (joint <= 11) {
        double roll = joint == 10 ? -p.roll : p.roll;
        return -roll * rad(roll > 0 ? 23. : 16.);
    }
    if (joint <= 13) {
        return -p.pitch * rad(p.pitch > 0 ? 24. : 19.);
    }
    if (joint == 14) {
        return p.yaw * rad(28.);
    }
    return p.brake * rad(joint <= 16 ? wyvern::brakeUpperDegrees : wyvern::brakeLowerDegrees);
}
} // namespace fly::contact
