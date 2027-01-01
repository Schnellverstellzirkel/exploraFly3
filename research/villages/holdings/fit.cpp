// Each call receives one rectangular pair of 1 m elevation windows from survey.py.
// All coordinates passed to the solver are relative to the southwest corner.
#include "../roof_fit.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

namespace {
template <class T> void receive(T *data, size_t count) {
    if (std::fread(data, sizeof(T), count, stdin) != count) {
        throw std::runtime_error("Truncated settlement window");
    }
}
} // namespace

int main(int argc, char **argv) try {
    using namespace gable;
    int header[3];
    receive(header, 3);
    auto [width, height, count] = header;
    if (width < 2 || width > 2048 || height < 2 || height > 2048 || count < 0 || count > 32768) {
        throw std::runtime_error("Invalid settlement window");
    }
    std::vector<float> terrain(width * height), surface(terrain.size());
    receive(terrain.data(), terrain.size());
    receive(surface.data(), surface.size());
    for (size_t i = 0; i < terrain.size(); ++i) {
        float h = surface[i] - terrain[i];
        surface[i] = h >= 0.f && h < 45.f ? h : 0.f;
    }
    Samples samples{terrain, surface, width, height, argc == 2 ? std::atoi(argv[1]) : -1};
    std::vector<Box> taken;
    for (int i = 0; i < count; ++i) {
        float xy[2];
        int type;
        receive(xy, 2);
        receive(&type, 1);
        Point p{{xy[0], xy[1]}, type, fly::village::family(type)};
        Solver solver(samples, p);
        solver.near(taken);
        Fit fit = solver.solve();
        auto &box = fit.box;
        auto z = samples.ground(box.centre);
        Evidence data, held;
        data.measure(samples, box, false);
        bool valid = accept(fit, data, p.use, z);
        for (auto &q : solver.blockers) {
            valid = valid && gap(q, box) > .25f;
        }
        if (valid) {
            taken.push_back(box);
            held.measure(samples, box, true);
        }
        // The unresolved half-turn faces down the local slope.
        auto forward = (p.use == Use::home || p.use == Use::cabin) ? box.u.perp() * -1.f : box.u;
        float angle = box.angle;
        if (samples.ground(box.centre + forward * 5.f) >
            samples.ground(box.centre - forward * 5.f)) {
            angle += pi;
        }
        std::printf("%d %d %.5f %.5f %.6f %.4f %.4f %.4f %.4f %d %d %d %d %.5f\n", valid,
                    int(p.use), box.centre.x, box.centre.y, angle, 2 * box.a, 2 * box.b,
                    box.eave() - z, box.peak - box.eave(), data.interior, data.accurate,
                    held.interior, held.accurate, held.sum);
    }
} catch (const std::exception &e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
