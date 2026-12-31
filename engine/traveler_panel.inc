// Coordinates on the instrument rack are in mm, right, down and out
// towards the pilot. The rack is flat under a deeply curved eyebrow.
// The two yokes and the engine control move along their own bushings.
struct Deck {
    Mesh &m;
    const Axes body = datum();
    const V3 origin = .828 * body.forward - .300 * body.up;
    const V3 down = unit(-body.up - .115 * body.forward);
    const V3 out = cross(down, body.right);
    const Axes basis{body.right, down, out};

    V3 place(V3 p) const { return origin + .001 * basis.world(p); }

    Vertex vertex(int part, V3 p, V3 normal, double u = 0., double v = 0., double code = 0.) const {
        return {pack(place(p), part), pack(basis.world(normal)), pack({u, v, code})};
    }

    // A circular turned part. Share vertices around a meridian, break
    // normals across steps. U,V run across the face in units of radius.
    void ring(int part, V3 p, double start, double end, double rise, int n) {
        size_t first = m.startOfBlock(n * (end ? 2 : 1) + !end);
        auto triangle = [&](size_t i, size_t j, size_t k) {
            m.indices.insert(m.indices.end(), {uint16_t(i), uint16_t(j), uint16_t(k)});
        };
        for (int i = 0; i < n; i++) {
            double a = (2 * pi / n) * i;
            V3 r{std::cos(a), std::sin(a)};
            V3 normal = unit(rise * r + (start - end) * zenith);
            m.vertices.push_back(vertex(part, p + r * start, normal, r.x, r.y));
            if (end) {
                m.vertices.push_back(vertex(part, p + r * end + rise * zenith, normal,
                                            r.x * end / start, r.y * end / start));
                size_t j = first + i * 2, k = first + ((i + 1) % n) * 2;
                m.face(j, j + 1, k + 1, k);
            } else {
                triangle(first + i, first + n, first + (i + 1) % n);
            }
        }
        if (!end) {
            m.vertices.push_back(vertex(part, p + rise * zenith, zenith));
        }
    }

    void knob(int part, V3 p, double r, double h, int n = 12) {
        double bevel = std::min(h * .65, .18 * r);
        ring(part, p, r, r, h - bevel, n);
        ring(part, p + (h - bevel) * zenith, r, r - bevel, bevel, n);
        ring(part, p + h * zenith, r - bevel, 0, 0, n);
    }

    // Stamped rectangular face and chamfered perimeter. Avoid tessellating
    // the unexposed backs or generating separate vertices for every edge.
    void box(int part, V3 p, double width, double height, double depth, double bevel = 1.) {
        double w = .5 * width, h = .5 * height;
        bevel = std::min({bevel, .8 * w, .8 * h, depth * .9});
        V3 corners[]{{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            V3 a = corners[i], b = corners[(i + 1) % 4];
            V3 n = (a + b) * .5;
            V3 s = p + hadamard({w, h}, a), t = p + hadamard({w, h}, b);
            V3 d = (depth - bevel) * zenith;
            m.quad(vertex(part, s, n), vertex(part, s + d, n), vertex(part, t + d, n),
                   vertex(part, t, n));
            if (bevel > 0) {
                V3 k = unit(n + zenith);
                m.quad(vertex(part, s + d, k), vertex(part, s + d + bevel * (zenith - a), k),
                       vertex(part, t + d + bevel * (zenith - b), k), vertex(part, t + d, k));
            }
        }
        face(part, p + depth * zenith, width - 2 * bevel, height - 2 * bevel);
    }

    void face(int part, V3 p, double w, double h, double code = 0.) {
        auto at = [&](double x, double y) {
            return vertex(part, p + V3{.5 * w * x, .5 * h * y}, zenith, x, y, code);
        };
        m.quad(at(-1, -1), at(-1, 1), at(1, 1), at(1, -1));
    }

    void print(V3 p, double h, std::string_view text) {
        // Five rows of three punches, top first. Spaces get the same
        // advance as letters on the embossed plastic strip.
        constexpr int mask[]{31599, 29850, 29671, 31207, 18925, 31183, 31695, 18727, 31727,
                             31215, 23530, 15083, 29263, 15211, 29647, 5071, 31567, 23533,
                             29847, 11044, 23277, 29257, 23549, 24573, 31599, 4843, 31695,
                             23275, 31183, 9367, 31597, 11117, 24557, 23213, 9389, 29351};
        double advance = h * .8;
        p.x -= .5 * advance * (text.size() - 1);
        for (char c : text) {
            int bits = c == '-' ? 448 : c >= 'A' ? mask[c - 'A' + 10] : c >= '0' ? mask[c - '0'] : 0;
            if (bits) {
                face(Legend, p, advance, h * 1.2, bits);
            }
            p.x += advance;
        }
    }

    void rack(Profile lip) {
        // Keep the outline from the moving-eye fit. The earlier draw
        // extruded the trim indefinitely and had no return into the rack.
        std::array<V3, std::size(survey::seam)> chin{}, edge{}, base{};
        for (size_t i = 0; i < lip.size(); ++i) {
            chin[i] = lip[i] - .027 * zenith - .00329 * north;
            V3 p = basis.local(chin[i] - origin) * 1000.;
            edge[i] = place({p.x, p.y});
            base[i] = place({p.x, 352});
        }
        size_t first = m.vertices.size();
        m.loft(Panel, lip, chin);
        for (size_t i = first; i < m.vertices.size(); ++i) {
            m.vertices[i].coordinates.y *= 27.f / 230.f;
        }
        m.loft(Rubber, chin, edge);
        m.loft(Powder, edge, base);
        // Return each end of the rack to the sill. The right end is
        // especially deep where the lip turns towards the passenger.
        for (size_t i : {size_t(0), lip.size() - 1}) {
            V3 p = basis.local(chin[i] - origin) * 1000.;
            V3 n = i == 0 ? east : -east;
            m.quad(vertex(Powder, p, n), vertex(Powder, {p.x, p.y}, n),
                   vertex(Powder, {p.x, 352}, n), vertex(Powder, {p.x, 352, p.z}, n));
        }
    }

    void gauge(int part, double x, double y, double r = 43.) {
        V3 c{x, y, 0};
        int n = r > 35 ? 36 : 24;
        bool bright = part == Course || part == Tacho;
        ring(Rubber, c, r + 2, r, 2, n);
        ring(Bakelite, c + 2 * zenith, r, r, 5, n);
        ring(bright ? Brushed : Powder, c + 7 * zenith, r, r - 2, 1.4, n);
        ring(Bakelite, c + 8.4 * zenith, r - 2, r - 4.5, 0, n);
        ring(Rubber, c + 8.4 * zenith, r - 4.5, r - 5, -4, n);
        ring(part, c + 4.4 * zenith, r - 5, 0, 0, n);
        if (r > 35) {
            for (double i : {-1., 1.}) {
                for (double j : {-1., 1.}) {
                    knob(Screw, {x + i * 35, y + j * 35, 0}, 3.35, 2.4, 8);
                }
            }
        }
        if (part == Altimeter || part == Course) {
            knob(Nickel, {x - 26, y + 34, 3}, 5.2, 15);
            knob(Brushed, {x - 26, y + 34, 16}, 6, 9);
        }
    }

    void electronic(int part, double y) {
        // 3.42 by 3.60 inch dual displays. The lower unit is a second
        // full depth instrument with its own bezel and rotary selector.
        constexpr double x = -34;
        box(Bakelite, {x, y, 0}, 86.9, 91.4, 13, 3);
        box(Rubber, {x, y - 3, 13}, 80, 60, 2);
        face(part, {x, y - 3, 15.1}, 75, 54);
        knob(Brushed, {x + 29, y + 34, 13}, 6, 3);
        knob(Nickel, {x + 29, y + 34, 15}, 5.2, 11);
        knob(Screw, {x - 31, y + 33, 13}, 4.2, 3);
        print({x, y - 37, 13.1}, 3., "AVIONICS");
    }

    void radios() {
        constexpr double x = 393;
        // Audio selector, map, twin frequency windows and transponder.
        box(Rubber, {x, 154, 0}, 163, 238, 6);
        box(Powder, {x, 56, 6}, 158, 38, 6);
        knob(Bakelite, {x - 60, 58, 12}, 10, 15);
        for (int i = 0; i < 6; ++i) {
            constexpr std::string_view keys[]{"MIC", "COM", "NAV", "DME", "ADF", "AUX"};
            double a = x - 36 + i * 19;
            box(Bakelite, {a, 51, 12}, 14, 8, 3);
            box(Bakelite, {a, 64, 12}, 14, 8, 3);
            print({a, 51, 15.1}, 2.6, keys[i]);
        }
        m.batch();
        box(Bakelite, {x, 116, 6}, 158, 78, 12);
        box(Rubber, {x, 112, 18}, 100, 58, 1);
        face(Navigator, {x, 112, 19.1}, 96, 54);
        for (double hand : {-1., 1.}) {
            double a = x + 64 * hand;
            knob(Nickel, {a, 140, 18}, 11, 12);
            knob(Bakelite, {a, 140, 30}, 8, 11);
            for (int i = 0; i < 3; ++i) {
                box(Powder, {a, 91. + 13. * i, 18}, 17, 9, 4);
                print({a, 91. + 13. * i, 22.1}, 3., i == 0 ? "NAV" : i == 1 ? "GPS" : "COM");
            }
        }
        for (int i = 0; i < 7; ++i) {
            box(Powder, {x - 42. + 14. * i, 147, 18}, 11, 6, 3);
        }
        box(Powder, {x, 182, 6}, 158, 51, 8);
        for (double hand : {-1., 1.}) {
            double a = x + 39 * hand;
            box(Brushed, {a, 170, 14}, 75, 21, 2);
            face(Comms, {a, 170, 16.1}, 72, 18, hand);
            knob(Nickel, {a + 9, 194, 14}, 8, 8);
            knob(Bakelite, {a + 9, 194, 22}, 7, 12);
            box(Ivory, {a - 12, 189, 14}, 12, 6, 4);
        }
        box(Bakelite, {x, 240, 6}, 158, 60, 6);
        for (int i = 0; i < 5; ++i) {
            double a = x - 58. + i * 29.;
            knob(Powder, {a, 228, 12}, 8, 14);
            knob(Bakelite, {a, 256, 12}, 10, 13);
            print({a, 216, 12.1}, 3.2, std::string_view("01234").substr(i, 1));
        }
    }

    void console();
    void surround();
    void column(double x);

    void install(Profile lip) {
        column(-34);
        column(514);
        m.batch();
        gauge(ClockLED, -219, 184, 29);
        gauge(Ammeter, -219, 251, 29);
        gauge(Airspeed, -142, 147);
        gauge(Coordinator, -142, 239);
        electronic(Attitude, 123);
        electronic(CompassRose, 226);
        gauge(Altimeter, 62, 131);
        gauge(Climb, 62, 225);
        gauge(Course, 154, 131);
        gauge(Tacho, 154, 225);
        m.batch();
        box(Bakelite, {169, 60, 0}, 132, 34, 2);
        print({169, 60, 2.1}, 16., "AA-5");
        box(Bakelite, {62, 75, 0}, 81, 19, 1);
        print({62, 71, 1.1}, 4.2, "FUEL PUMP");
        print({62, 79, 1.1}, 6., "ON");
        m.batch();
        radios();
        m.batch();
        // Clamped chart reader with a raised rubber surround.
        box(Bakelite, {254, 176, 0}, 58, 110, 31, 4);
        box(Brushed, {254, 176, 31}, 87, 181, 15, 4);
        box(Rubber, {254, 176, 46}, 83, 177, 4);
        face(MovingMap, {254, 176, 50.1}, 77, 158);
        for (double h : {-1., 1.}) {
            box(Bakelite, {254, 176 + h * 90, 34}, 46, 10, 21, 3);
            knob(Screw, {236, 176 + h * 90, 54}, 3, 2);
            knob(Screw, {272, 176 + h * 90, 54}, 3, 2);
        }
        m.batch();
        // Unoccupied ports beyond the radios and the glove compartment.
        for (double x : {584., 685.}) {
            ring(Brushed, {x, 149, 0}, 41, 39, 3, 32);
            ring(Bakelite, {x, 149, 3}, 39, 36, 0, 32);
            ring(Powder, {x, 149, 3}, 36, 0, 0, 32);
        }
        box(Bakelite, {640, 200, 0}, 98, 16, 1);
        print({640, 200, 1.1}, 4.2, "NO SMOKING");
        box(Bakelite, {641, 247, 0}, 194, 77, 9, 3);
        box(Powder, {641, 247, 9}, 188, 70, 7, 2);
        knob(Nickel, {641, 238, 16}, 6, 5);
        box(Bakelite, {625, 72, 0}, 104, 49, 1);
        print({625, 56, 1.1}, 5., "CHECK LIST");
        print({625, 70, 1.1}, 4.2, "FUEL   OIL   TRIM");
        print({625, 83, 1.1}, 4.2, "FLAPS   LIGHTS");
        m.batch();
        console();
        m.batch();
        rack(lip);
        m.batch();
        surround();
    }
};

void Mesh::panel(Profile lip) { Deck{*this}.install(lip); }

void Deck::column(double x) {
    V3 pivot{x, 318};
    knob(Bakelite, pivot, 24, 6, 24);
    knob(Brushed, pivot + 6 * zenith, 17, 7, 24);
    knob(Rubber, pivot + 13 * zenith, 15, 4, 24);
    size_t moving = m.vertices.size();
    ring(Nickel, pivot - 92 * zenith, 10.5, 10.5, 355, 16);
    knob(Bakelite, pivot + 254 * zenith, 23, 36, 24);
    // Swept casting and moulded grips. Section radii swell at both
    // shoulders then close down around the thumb rests.
    constexpr V3 shape[]{{-120, -91, 314}, {-119, -85, 314}, {-113, -60, 309},
                         {-104, -29, 300}, {-97, 8, 291},    {-86, 20, 286},
                         {-56, 22, 281},   {-33, 14, 281},   {0, 9, 281},
                         {33, 14, 281},    {56, 22, 281},    {86, 20, 286},
                         {97, 8, 291},     {104, -29, 300},  {113, -60, 309},
                         {119, -85, 314},  {120, -91, 314}};
    constexpr int n = 48, sides = 12;
    size_t first = m.startOfBlock((n + 1) * sides);
    for (int i = 0; i <= n; ++i) {
        double t = i / 3.;
        V3 axis = unit(spline(shape, t + .001) - spline(shape, t - .001));
        V3 across = unit(cross(axis, zenith)), up = cross(across, axis);
        double radius = std::lerp(11., 16., std::min(1., std::abs(t - 8.) / 5.));
        if (i == 0 || i == n) {
            radius = .1;
        }
        for (int j = 0; j < sides; ++j) {
            double a = 2 * pi * j / sides;
            V3 normal = across * std::cos(a) + up * std::sin(a);
            auto point = pivot + spline(shape, t) + radius * normal;
            m.vertices.push_back(vertex(Rubber, point, normal));
            if (i) {
                size_t k = first + i * sides, b = k + (j + 1) % sides;
                m.face(k + j - sides, b - sides, b, k + j);
            }
        }
    }
    m.stock(Bakelite, {place(pivot + V3{0, 9, 284}), {basis.right, -down, out},
                       {.069, .037, .025}, .019});
    box(Brushed, pivot + V3{0, 9, 309}, 90, 14, 1);
    box(Rubber, pivot + V3{0, 9, 310}, 88, 12, 1);
    // Pivot and travel stay in airframe space. The unexposed end of
    // the shaft slides inside the ferrule even at maximum aft command.
    for (size_t i = moving; i < m.vertices.size(); ++i) {
        m.vertices[i].normal.w = 1.f;
        m.vertices[i].coordinates = pack(place(pivot));
    }
}

void Deck::console() {
    // The white keylines are stepped edges on the switch banks.
    for (double x : {-158., 238., 647.}) {
        double width = x == 238 ? 466 : 189;
        box(Brushed, {x, 318, 0}, width, 54, 6, 2.);
        box(Bakelite, {x, 318, 6}, width - 3, 51, 2);
    }
    for (int i = 0; i < 6; ++i) {
        constexpr std::string_view switches[]{"PUMP", "NAV", "BEACON", "HEAT", "TAXI", "LAND"};
        double a = 22. + i * 22.;
        box(Ivory, {a, 320, 8}, 17, 31, 4);
        box(Rubber, {a, 320, 12}, 11, 24, 4);
        box(Powder, {a, 326, 16}, 10, 10, 3);
        print({a, 299, 8.1}, 3., switches[i]);
    }
    for (double x : {-219., -171., -112., 181., 252., 314.}) {
        knob(Brushed, {x, 319, 8}, 14, 4);
        knob(Bakelite, {x, 319, 12}, 11, 20);
        print({x, 299, 8.1}, 3.8, x == -219 ? "START" : x == -171 ? "MASTER" : x == -112 ? "AVIONICS" :
                  x == 181 ? "DIM" : x == 252 ? "HEAT" : "PULL");
    }
    for (int i = 0; i < 13; ++i) {
        double x = i < 5 ? 354 + i * 24 : 570 + (i - 5) * 22;
        knob(Brushed, {x, 320, 8}, 8.5, 4);
        knob(i < 5 ? Bakelite : Ivory, {x, 320, 12}, 7.5, 12);
    }
    box(Powder, {239, 389, -28}, 251, 78, 35, 4);
    box(Brushed, {239, 388, 7}, 227, 63, 2);
    box(Bakelite, {239, 388, 9}, 224, 60, 1);
    for (double x : {166., 215., 264., 313.}) {
        knob(Brushed, {x, 390, 10}, 13, 17);
        knob(Nickel, {x, 390, 26}, 10, 6);
        if (x != 215 && x != 264) {
            knob(Bakelite, {x, 390, 32}, 10, 16);
            continue;
        }
        bool throttle = x == 215;
        print({x, 367, 10.1}, 4., throttle ? "THROTTLE" : "MIXTURE");
        size_t moving = m.vertices.size();
        double z = throttle ? 110 : 71;
        ring(Nickel, {x, 390, -39}, 3., 3., z + 39, 12);
        knob(throttle ? Rubber : RedKnob, {x, 390, z}, 16, 29, 18);
        knob(Nickel, {x, 390, z + 29}, 10, 3, 16);
        if (throttle) {
            for (size_t i = moving; i < m.vertices.size(); ++i) {
                m.vertices[i].normal.w = 2.f;
            }
        }
    }
    box(Powder, {239, 540, -40}, 141, 231, 66, 9);
    box(Brushed, {239, 493, 26}, 116, 100, 2);
    box(Bakelite, {239, 493, 28}, 113, 97, 1);
    print({239, 456, 29.1}, 5., "FUEL");
    print({205, 482, 29.1}, 5., "LEFT");
    print({273, 482, 29.1}, 5., "RIGHT");
    knob(Brushed, {239, 503, 29}, 13, 8);
    box(Nickel, {239, 492, 37}, 9, 41, 5);
}

void Deck::surround() {
    // Lower skin, toe board, floor, sill and side-panel arm rests. Extend
    // the support planes beyond their joins so a moving eye cannot look
    // through the gap between the curved eyebrow and the flat firewall.
    box(Footwell, {255, 483, -245}, 1110, 680, 82, 6);
    box(Footwell, {255, 770, -241}, 1110, 44, 1420, 12);
    for (double x : {-34., 514.}) {
        box(Footwell, {x, 394, -152}, 242, 122, 136, 8);
        box(Powder, {x, 390, -16}, 142, 49, 6);
        for (int i = 0; i < 4; ++i) {
            box(Rubber, {x, 375. + 10 * i, -10}, 126, 6, 3);
        }
        for (double d : {-69., 69.}) {
            box(Powder, {x + d, 617, -175}, 37, 178, 86, 5);
            box(Bakelite, {x + d, 589, -89}, 86, 106, 28, 8);
            for (int i = 0; i < 6; ++i) {
                box(Rubber, {x + d, 549. + i * 16, -61}, 74, 7, 7, 3);
            }
        }
        m.stock(Cushion, {place({x + 25, 571, 757}), {basis.right, -down, out},
                          {.220, .071, .267}, .055});
    }
    m.batch();
    for (double x : {-286., 802.}) {
        double side = x < 0 ? 1 : -1;
        // End the sliding channel under the cowl shoulder. The higher
        // side moulding rises aft together with the outside guide.
        box(Footwell, {x + side * 4, 516, -245}, 52, 565, 343, 4);
        box(Trim, {x, 515, -28}, 52, 741, 1208, 8);
        box(Bakelite, {x, 151, 129}, 59, 39, 1033, 8);
        box(Powder, {x + side * 29, 396, 254}, 6, 228, 712, 2);
        // Rolled window rebate, exposed guide, moulded arm rest and trim.
        box(Brushed, {x + side * 18, 133, 142}, 16, 9, 1006, 3);
        box(Rubber, {x + side * 4, 132, 141}, 13, 16, 1006, 4);
        box(Bakelite, {x + side * 31, 205, 132}, 10, 52, 974, 3);
        box(Brushed, {x + side * 37, 225, 133}, 3, 3, 971, .8);
        m.stock(Cushion, {place({x + side * 61, 366, 616}), {basis.right, -down, out},
                          {.035, .031, .251}, .019});
        for (double z : {172., 411., 685., 946.}) {
            m.button(place({x + side * 37, 203, z}), .0041, side * body.right);
        }
    }
    m.batch();
    // Carry the existing port bow down to its base on the sill.
    V3 outer[]{survey::seal[0], survey::flange[0], survey::trim[0], survey::side[0]};
    V3 foot[]{body.world({-.259, .456, -.407}), body.world({-.253, .439, -.407}),
              body.world({-.253, .335, -.407}), body.world({-.281, .325, -.407})};
    for (int i = 0; i < 3; i++) {
        int j = i + 1;
        V3 n = unit(cross(outer[j] - outer[i], foot[i] - outer[i]));
        n = dot(n, outer[i]) > 0 ? -n : n;
        int part = i == 1 ? CanopyPost : Rubber;
        m.quad({pack(outer[i], part), pack(n)}, {pack(outer[j], part), pack(n)},
               {pack(foot[j], part), pack(n)}, {pack(foot[i], part), pack(n)});
    }
}
