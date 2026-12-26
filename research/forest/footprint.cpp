#include "views.hpp"
#include "survey.hpp"
#include <cstdio>
using namespace fly;

struct Summary {
    const char *label;
    std::vector<float> q;

    void print() {
        std::sort(q.begin(), q.end());
        auto sample = [&](double f) { return q[size_t((q.size() - 1) * f)]; };
        printf("%18s  %8.3f %8.3f %8.3f\n", label, sample(.1), sample(.5), sample(.9));
    }
};

int main() {
    auto view = reference("olden");
    Terrain field;
    field.load({&view.map, 1}, 1);
    Survey survey;
    survey.read(field);
    auto &veg = survey.cells[1];
    auto camera = view.scene.camera;
    auto lens = camera.lens(1280. / 786);
    Summary eastings{"easting"}, northings{"northing"}, alt{"height"}, slant{"slant"},
        scale{"m/pixel"}, density{"fraction"}, light{"cosine"}, slope{"up"}, tree{"15m projection"},
        crown{"5m diameter"}, vangle{"view cosine"};
    for (int j = 399; j < 493; j += 2) {
        for (int i = 388; i < 504; i += 2) {
            V3 dir = lens.ray((i + .5) / 640. - 1, (j + .5) / 393. - 1);
            Point p;
            for (double d = 0; d < 15000; d += 3) {
                p = camera.eye + dir * d;
                p.z += (p.x - camera.eye.x) * (p.x - camera.eye.x) / (2 * 6371000) +
                       (p.y - camera.eye.y) * (p.y - camera.eye.y) / (2 * 6371000);
                if (p.z <= field.ground(p)) {
                    break;
                }
            }
            auto g = (p - field.origin) / 10;
            int k = int(g.x) + int(g.y) * gridSide;
            auto n = unit(zenith - field.gradient(p.x, p.y));
            auto a = lens.project(p - camera.eye), b = lens.project(p - camera.eye + zenith * 15.);
            double dy = dot(p - camera.eye, camera.axes.forward) * lens.up.w / 393.;
            eastings.q.push_back(p.x + 379200);
            northings.q.push_back(p.y + 6845000);
            alt.q.push_back(p.z);
            slant.q.push_back(length(p - camera.eye));
            scale.q.push_back(dy);
            density.q.push_back((veg[k] >> 12) / 15.);
            light.q.push_back(dot(n, view.scene.light.sun));
            slope.q.push_back(n.z);
            vangle.q.push_back(dot(n, -dir));
            tree.q.push_back(std::hypot((b.x - a.x) * 640, (b.y - a.y) * 393));
            crown.q.push_back(5. / dy);
        }
    }
    printf("116 x 94 crown segment · deciles p10/p50/p90\n");
    for (auto m : {&eastings, &northings, &alt, &slant, &scale, &density, &light, &slope, &tree,
                   &crown, &vangle}) {
        m->print();
    }
}
