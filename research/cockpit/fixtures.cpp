#include "cockpit.cpp"
#include "framing.hpp"
#include "eyewear.hpp"
#include "../cockpitmatch/triangles.hpp"
#include <cstdio>

namespace {
void assess(const char *label, const Model &lights, const Model &other) {
    Tree full(lights);
    auto all = full.compare(other);
    Model lamps = lights;
    lamps.indices.clear();
    for (size_t i = 0; i < lights.indices.size(); i += 3) {
        auto &v = lights.vertices[lights.indices[i]];
        if (int(v.point.w) == rocker) {
            continue;
        }
        lamps.indices.insert(lamps.indices.end(), lights.indices.begin() + i,
                             lights.indices.begin() + i + 3);
    }
    auto bodies = Tree(lamps).compare(other);
    printf("%s,%.3f,%d,%.3f,%d\n", label, 1000 * std::sqrt(all.gap2), all.pairs,
           1000 * std::sqrt(bodies.gap2), bodies.pairs);
}
} // namespace

int main() {
    Builder lamps;
    floods(lamps);
    puts("component,fixtureGapMm,contacts,bodyGapMm,bodyContacts");
    auto compare = [&](const char *name, auto create) {
        Builder b;
        create(b);
        assess(name, lamps, b);
    };
    compare("glass", [](Builder &b) { b.glazing(); });
    compare("frame", [](Builder &b) { framing(b); });
    compare("hull", [](Builder &b) { b.fuselage(); });
    compare("coaming", coaming);
    compare("lining", cockpitframe);
    compare("sights", sights);
    compare("panel", [](Builder &b) {
        blindPanel(b);
        for (int s : {-1, 1}) {
            sidePanel(b, s);
            lowerPanel(b, s);
        }
    });
    compare("compass", backupCompass);
    Builder crew;
    controls(crew);
    crew.crew();
    assess("neutral", lamps, crew);
    // The throttle and the glove are the only moving parts within reach
    // of the shelf fixture. Test their rigid arcs about their shared pin.
    Tree tree(lamps);
    Builder warning;
    coaming(warning);
    for (const auto &v : warning.vertices) {
        if (int(v.point.w) != light || v.param.x != .5f || v.param.y != .5f) {
            continue;
        }
        V3 p = v.point.xyz();
        for (V3 source : {eye, eye + eyewear::corner}) {
            int visible = tree.firstBlocker(source, p) < 0;
            for (int j = 0; j < 20; ++j) {
                double a = 2 * pi * j / 20.;
                V3 offset = .006 * (east * std::cos(a) + zenith * std::sin(a));
                visible += tree.firstBlocker(source, p + offset) < 0;
            }
            printf("warning %.0f from %.3f, %d/21\n", v.param.w, source.x, visible);
        }
    }
    Query low;
    Model near;
    near.vertices = crew.vertices;
    for (size_t i = 0; i < crew.indices.size(); i += 3) {
        auto &v = crew.vertices[crew.indices[i]];
        if (v.param.z == 4.f || v.param.z == 8.5f) {
            near.indices.insert(near.indices.end(), crew.indices.begin() + i,
                                crew.indices.begin() + i + 3);
        }
    }
    for (int k = -50; k <= 50; ++k) {
        double dy = .077 * k / 50.;
        double s = dy / .14, c = std::sqrt(1. - s * s);
        for (auto index : near.indices) {
            auto &p = crew.vertices[index].point;
            auto &q = near.vertices[index].point;
            q.y = .056 + c * (p.y - .056) + s * (p.z - .862);
            q.z = .862 - s * (p.y - .056) + c * (p.z - .862);
        }
        auto sample = tree.compare(near);
        if (sample.gap2 < low.gap2) {
            low = sample;
        }
    }
    printf("throttleGlove,%.3f,%d\n", 1000 * std::sqrt(low.gap2), low.pairs);
}
