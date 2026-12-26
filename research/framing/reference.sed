# Recreate the initial windows in the private benchmark object.
s/bowBase + .012 \* std::sin/bowBase - .108 * std::sin/
s/sweep(paint, curve<56>\(.*return hoodPoint\)/sweep(rail, curve<56>\1/
/^    framing(b);/c\
    for (double s : {-1., 1.}) {\
        b.rod(rail, {s * .389, .325, 1.097}, {s * .393, -1.305, 1.041}, .016, .011, 9);\
    }
/^    hoodGlass(\*this);/,/^    quarterGlass(\*this, pillar);/c\
    patch(glass, 48, 32, [](double u, double v) {\
        return hoodPoint(u, std::lerp(-1.58, arch(u).y, v));\
    });\
    patch(windscreen, 24, 8, [](double u, double v) { return frontPane(2*u-1, v); });\
    for (double s : {-1., 1.}) {\
        patch(windscreen, 16, 14, [&](double u, double v) {\
            V3 upper = arch(.5 + s * std::lerp(.5, pillar, u)), lower = sill(s);\
            V3 toe = railPoint(std::lerp(bowBase, glassBase, v));\
            toe.x *= s;\
            V3 start = arch(.5 + s * .5);\
            return upper + (lower-upper)*v + (toe - (start + (lower-start)*v))*(1-u);\
        }, s > 0.);\
    }
