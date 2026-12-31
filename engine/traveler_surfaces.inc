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

// Continue the original measured port bow across the opposite side.
// The crown stations are shared exactly with the existing header. The
// lower rebate meets the new sill on both sides.
void Mesh::starboard() {
    const auto body = datum();
    auto mirror = [&](V3 p) { return p + body.right * (2. * (.26 - dot(p, body.right))); };
    std::array<V3, 14> seal{}, flange{}, trim{}, side{};
    for (size_t i = 0; i + 1 < seal.size(); ++i) {
        seal[i] = mirror(survey::seal[i]);
        flange[i] = mirror(survey::flange[i]);
        trim[i] = mirror(survey::trim[i]);
        side[i] = mirror(survey::side[i]);
    }
    seal.back() = std::end(survey::seal)[-1];
    flange.back() = std::end(survey::flange)[-1];
    trim.back() = std::end(survey::trim)[-1];
    side.back() = trim.back() + body.right * .026;
    arch(seal, flange);
    loft(Trim, flange, trim, 5, .012);
    loft(Reveal, side, trim, 5, .001);
    V3 foot = body.world({.790, .424, -.386});
    V3 top[]{seal[0], flange[0], trim[0], side[0]};
    V3 base[]{foot + body.forward * .09, foot + body.forward * .08 - body.right * .027,
              foot - body.forward * .049 - body.right * .027, foot - body.forward * .057};
    for (int i = 0; i < 3; ++i) {
        loft(i == 1 ? Trim : Rubber, Profile(top + i, 2), Profile(base + i, 2), 1);
    }
}
