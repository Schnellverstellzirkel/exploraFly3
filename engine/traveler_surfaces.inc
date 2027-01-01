// The reference origin is the calibrated eye. Recover the same station
// and axes as Body::fromCabin before adding structure further outboard.
void Mesh::wings() {
    const auto body = datum();
    const auto centre = shaft::hub - body.forward * ahead;
    constexpr double chord = 53.32 * inch, half = Traveler::span * .5;
    constexpr double split = 2.62, tip = 4.65;
    constexpr double hinge = .80;
    const double dihedral = std::tan(rad(5.)), incidence = std::tan(rad(3.5));
    // Approximate upper ordinates of the modified 15% section. Cosine
    // sampling rounds the nose. The tip rolls down into the end fairing.
    auto skin = [&](double s, double x) {
        double fair = std::clamp((std::abs(s) - tip) / (half - tip), 0., 1.);
        double h = .75 * (.2969 * std::sqrt(x) + x * (-.126 + x * (-.3516 +
                                                  x * (.2843 - .1036 * x))));
        double camber = .074 * x * (1. - x);
        double y = .36 - chord * x - .060 * fair * fair * (1. - x);
        double z = -.544 + dihedral * (std::abs(s) - .508) + incidence * y +
                   chord * (h + camber) - .036 * fair * fair;
        return V3{s, y, z};
    };
    for (double hand : {-1., 1.}) {
        auto patch = [&](double root, double end, double a, double b, int control) {
            size_t first = vertices.size();
            int nx = root == tip ? 8 : 3;
            auto at = [&](double u, double v) {
                double x = std::lerp(a, b, .5 - .5 * std::cos(v * pi));
                return std::pair{hand * std::lerp(root, end, u), x};
            };
            parametric(WingSkin, nx, control ? 6 : 24, [&](double u, double v) {
                auto [s, x] = at(u, v);
                return centre + body.world(skin(s, x));
            });
            for (size_t i = first; i < vertices.size(); ++i) {
                auto &v = vertices[i];
                auto [s, x] = at(v.coordinates.x, v.coordinates.y);
                auto arm = skin(s, x) - skin(s, hinge);
                v.coordinates = pack({s, x, arm.y}, arm.z);
                v.normal.w = float(control);
            }
        };
        patch(.45, split, 0., hinge, 0);
        patch(.515, split, hinge, 1., 3);
        batch();
        patch(split, tip, 0., hinge, 0);
        patch(split, tip, hinge, 1., 4);
        patch(tip, half, 0., 1., 0);
        auto lamp = centre + body.world(skin(hand * (half - .032), .055));
        stock(WingTipLight, {lamp, body, {.040, .059, .023}, .020});
        batch();
    }
}

// The right arch starts at the last measured station of the fitted
// liner. Continue its three outlines around the starboard side light.
// The two posts are at different angles to the off-centre pilot.
void Mesh::starboard() {
    const auto body = datum();
    constexpr V3 rim[]{{.766, .456, -.407}, {.770, .460, -.217}, {.769, .464, -.148},
                       {.765, .467, -.090}, {.754, .470, -.046}, {.732, .471, -.012},
                       {.699, .473, .016},  {.665, .475, .034},  {.625, .478, .049},
                       {.595, .474, .061}};
    constexpr V3 land[]{{.755, .439, -.407}, {.755, .446, -.217}, {.755, .449, -.148},
                        {.752, .454, -.090}, {.744, .458, -.041}, {.723, .459, .001},
                        {.692, .458, .032},  {.657, .457, .052},  {.616, .456, .067},
                        {.585, .455, .078}};
    constexpr V3 opening[]{{.755, .335, -.407}, {.755, .345, -.217}, {.752, .354, -.148},
                           {.748, .362, -.09},  {.742, .369, -.046}, {.734, .373, -.005},
                           {.723, .372, .046},  {.713, .361, .071},  {.701, .334, .082},
                           {.646, .347, .138}};
    static_assert(std::size(rim) == std::size(land) && std::size(land) == std::size(opening));
    std::array<V3, std::size(rim) + 1> seal{}, flange{}, trim{}, side{};
    for (size_t i = 0; i < std::size(rim); ++i) {
        seal[i] = body.world(rim[i]);
        flange[i] = body.world(land[i]);
        trim[i] = body.world(opening[i]);
        side[i] = trim[i] + body.right * .018;
    }
    seal.back() = std::end(survey::seal)[-1];
    flange.back() = std::end(survey::flange)[-1];
    trim.back() = std::end(survey::trim)[-1];
    arch<Facing::VU>(seal, flange);
    loft(CanopyPost, flange, trim, 5);
    constexpr size_t stations = std::size(opening) - 1;
    rebate<Facing::UV>(Profile(side).first(stations), Profile(trim).first(stations));
    batch();
    roof(trim);
}

// Follow the boundary order and subdivisions of header.py. Sweep the
// existing padding and liner edges aft to avoid daylight at the joints.
void Mesh::roof(Profile trim) {
    auto body = datum();
    auto aft = [&](V3 p, double v) { return p + v * (.011 * body.up - 1.218 * body.forward); };
    auto strip = [&](auto at, int n) {
        parametric(RoofPad, n, 3, [&](double u, double v) { return aft(at(u), v); });
    };
    auto curve = [&](Profile profile, int divisions) {
        strip([&](double u) { return spline(profile, u * (profile.size() - 1)); },
              (profile.size() - 1) * divisions);
    };
    auto fan = [&](int part, V3 anchor, int count, auto edge) {
        V3 n = unit(cross(edge(0.) - anchor, edge(1.) - anchor));
        if (dot(n, anchor) > 0.) n = -n;
        size_t first = startOfBlock(count + 2);
        vertices.push_back({pack(anchor, part), pack(n)});
        for (int i = 0; i <= count; ++i) {
            vertices.push_back({pack(edge(double(i) / count), part), pack(n)});
            if (i) {
                indices.insert(indices.end(), {uint16_t(first), uint16_t(first + i),
                                               uint16_t(first + i + 1)});
            }
        }
    };
    auto join = [&](V3 anchor, V3 p, V3 q) {
        // The pad return and the two straight liner joints form a fan.
        fan(RoofPad, anchor, 6, [&](double v) {
            return p + (q - p) * v - .012 * north * (4. * v * (1. - v));
        });
        strip([&](double u) { return anchor + (q - anchor) * u; }, 1);
    };
    V3 port = survey::trim[std::size(survey::side) - 1];
    // Continue the moulded shoulder back above the port rail. Match
    // both contact distances at the joint with the fitted shell.
    auto corner = survey::top[0];
    auto start = vertices.size();
    parametric(FrameLiner, 1, 3,
               [&](double u, double v) { return aft(corner + (port - corner) * u, v); });
    for (size_t i = start; i < vertices.size(); ++i) {
        auto &v = vertices[i];
        auto p = v.point.xyz();
        v.coordinates = {float(length(p - aft(corner, v.coordinates.y))), .25f, .05f,
                         float(length(p - port))};
    }
    curve(survey::top, 9);
    auto shoulder = Profile(survey::trim).last(3);
    join(shoulder[0], std::end(survey::pad)[-1], std::end(survey::top)[-1]);
    curve(shoulder, 7);
    strip([&](double u) { return spline(trim, trim.size() - 1. - 2. * u); }, 10);
    for (double hand : {-1., 1.}) {
        batch();
        V3 upper = hand < 0 ? port : trim[trim.size() - 3];
        V3 lower = upper + body.right * (hand * .019) - .036 * body.up;
        // The measured port return already reaches the top of the rail.
        // Match all subdivisions of its cambered edge before easing
        // down to the straight section behind the canopy bow.
        if (hand > 0) {
            fan(CanopyPost, lower, 10,
                [&](double u) { return spline(trim, trim.size() - 3. - 2. * u); });
        }
        auto rail = [&](double u, double v) {
            double t = hand < 0 ? std::max(0., 1. - 6. * v) : 0.;
            double blend = t * t * (3. - 2. * t);
            V3 end = lower + (std::end(survey::side)[-1] - lower) * blend;
            return aft(upper + u * (end - upper) - north * (.004 * u * (1. - u) * blend), v);
        };
        // Concentrate the subdivisions where the section turns through
        // the corner. The underside seal narrows at its front end.
        auto distance = [hand](double v) { return hand < 0 ? v * v : v; };
        int divisions = hand < 0 ? 36 : 5;
        parametric(CanopyPost, hand < 0 ? railSteps : 3, divisions,
                   [&](double u, double v) { return rail(u, distance(v)); });
        parametric(Rubber, 1, divisions, [&](double u, double v) {
            double f = distance(v);
            double width = hand < 0 ? std::min(1., .07 + 8. * f) : 1.;
            return rail(1., f) + u * width * (.014 * hand * body.right + .013 * body.up);
        });
        for (double f : {.087, .365, .632}) {
            button(rail(.5, f), .0038, -hand * body.right);
        }
    }
}
