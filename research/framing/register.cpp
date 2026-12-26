#include "framing.hpp"

#include <cstdio>
#include <fstream>
#include <string>

using namespace fly;
using namespace fly::wyvern;

namespace {
struct Pixel {
    double x, y;
};

struct Projection {
    double cx, cy, scale, id;
    V3 right, down, toward;

    bool read(std::string path) {
        std::ifstream in(path);
        int width, height;
        in >> width >> height >> cx >> cy >> scale >> id;
        for (auto v : {&right, &down, &toward}) {
            in >> v->x >> v->y >> v->z;
        }
        return bool(in);
    }

    Pixel project(V3 p) const {
        double f = scale / (1. - id * dot(toward, p));
        return {cx + f * dot(p, right), cy + f * dot(p, down)};
    }
};

struct Marks {
    const char *name;
    Pixel frontTop, frontFoot, rearTop, rearFoot;
};

constexpr Marks scans[] = {
    {"WN334-side", {514, 128}, {514, 157}, {594, 132}, {594, 156}},
    {"VZ796", {600, 225}, {589, 259}, {536, 230}, {524, 258}},
    {"VZ749", {638, 584}, {640, 599}, {580, 578}, {585, 592}},
};
// Earlier hoods have a different aft assembly. Compare the front only.
constexpr Marks earlyScans[] = {
    {"VZ751", {495, 116}, {496, 154}, {}, {}},
    {"VZ753", {385, 247}, {388, 275}, {}, {}},
};
using Points = std::array<V3, 4>;

Points trim(const Projection &pr, bool modern) {
    auto front = [=](double t) {
        double fixed = modern ? arch(t).y : .394 - .108 * std::sin(pi * t);
        return hoodPoint(t, fixed - .051);
    };
    auto rear = [=](double t) { return hoodPoint(t, modern ? aftBow : -.76); };
    auto corner = [&](const auto &bow) {
        bool starboard = pr.toward.x > 0.;
        if (!modern) {
            return bow(starboard ? 1. : 0.) + zenith * .020;
        }
        double lo = .5, hi = 1.;
        for (int i = 0; i < 32; ++i) {
            double t = .5 * (lo + hi);
            auto p = bow(t);
            if (p.z > hoodLip(p.y)) {
                lo = t;
            } else {
                hi = t;
            }
        }
        return bow(starboard ? hi : 1. - hi);
    };
    return {front(.5), corner(front), rear(.5), corner(rear)};
}

struct Stats {
    double sum{}, height{};
    int n{};

    void add(Pixel ref, Pixel guess) {
        double dx = guess.x - ref.x, dy = guess.y - ref.y;
        sum += dx * dx + dy * dy;
        height += dy * dy;
        ++n;
    }

    void report(const char *label) const {
        printf("%s %d marks, radial RMS %.2f px, vertical RMS %.2f px\n", label, n,
               std::sqrt(sum / n), std::sqrt(height / n));
    }
};

void compare(const Marks &marks, const Projection &pr, Stats &before, Stats &after) {
    auto old = trim(pr, false), current = trim(pr, true);
    printf("%s\n", marks.name);
    std::array<Pixel, 4> refs = {marks.frontTop, marks.frontFoot, marks.rearTop, marks.rearFoot};
    Stats early, late;
    for (size_t i = 0; i < refs.size(); ++i) {
        if (refs[i].x == 0) {
            continue;
        }
        auto a = pr.project(old[i]), c = pr.project(current[i]);
        auto target = refs[i];
        before.add(target, a);
        after.add(target, c);
        early.add(target, a);
        late.add(target, c);
        printf("ref %.0f %.0f old %.2f %.2f new %.2f %.2f px\n", target.x, target.y, a.x, a.y, c.x,
               c.y);
    }
    early.report("Initial");
    late.report("Fitted");
}

} // namespace

int main(int argc, char **argv) {
    if (argc != 2) {
        std::fprintf(stderr, "framing-register camera-directory\n");
        return 1;
    }
    Stats previous, current;
    for (auto &m : scans) {
        Projection pr;
        if (!pr.read(std::string(argv[1]) + "/" + m.name + ".txt")) {
            return 2;
        }
        compare(m, pr, previous, current);
    }
    previous.report("All initial");
    current.report("All fitted");
    Stats earlyBefore, earlyAfter;
    for (auto &m : earlyScans) {
        Projection pr;
        if (!pr.read(std::string(argv[1]) + "/" + m.name + ".txt")) {
            return 2;
        }
        compare(m, pr, earlyBefore, earlyAfter);
    }
    earlyBefore.report("Earlier hoods initial");
    earlyAfter.report("Earlier hoods fitted");
}
