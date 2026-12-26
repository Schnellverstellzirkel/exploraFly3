#include "footprint.hpp"
#include <cstdio>
using namespace farm;

struct Error {
    int n{};
    double square{}, abs{};

    void add(V3 e) {
        square += fly::norm2(e);
        abs += std::abs(e.x) + std::abs(e.y) + std::abs(e.z);
        ++n;
    }

    double rms() const { return std::sqrt(square / (n * 3)); }

    double mae() const { return abs / (n * 3); }
};

// Compare local and parcel-wide reflectance. Held folds still contribute
// near-infrared boundary information. Their visible bands enter neither
// the model nor the smoothing kernel.
V3 local(const Fields &field, std::span<const Albedo> model, const Core &target, int held,
         int block, bool useNIR) {
    constexpr int radius = 3;
    auto parent = model[target.face];
    Average support;
    if (useNIR) {
        support.add(parent.value, .125);
    }
    int u = target.cell % side, v = target.cell / side;
    for (int j = std::max(0, v - radius); j <= std::min(side - 1, v + radius); ++j) {
        for (int i = std::max(0, u - radius); i <= std::min(side - 1, u + radius); ++i) {
            int id = field.lookup[j * side + i];
            if (id < 0) {
                continue;
            }
            const auto &c = field.cores[id];
            if (c.face != target.face || fold(c, block) == held) {
                continue;
            }
            double distance = ((i - u) * (i - u) + (j - v) * (j - v)) / double(radius * radius);
            if (distance >= 1.) {
                continue;
            }
            double w = (1. - distance) * (1. - distance) * confidence(c);
            if (useNIR) {
                double d = (c.summer.nir - target.summer.nir) * .0001 / .035;
                w *= 1. / (1. + d * d);
            }
            support.add(c.colour, w);
        }
    }
    return support.mass > 0 ? support.mean() : parent.value;
}

// Push the interpolated result through the sensor's 10 m footprint.
// Predictions for every neighbour must exclude the entire test fold.
void supportError(const Fields &field, int block) {
    Error area;
    for (int f = 0; f < 5; f++) {
        auto ground = predict(field, f, block);
        for (size_t i = 0; i < field.cores.size(); ++i) {
            const auto &c = field.cores[i];
            if (fold(c, block) != f || !pure(c) || !ground[i].mass) {
                continue;
            }
            int x0 = c.cell % side * 10, y0 = c.cell / side * 10;
            V3 energy{};
            double open = 0;
            for (int y = y0; y < y0 + 10; ++y) {
                for (int x = x0; x < x0 + 10; ++x) {
                    auto s = evaluate(field, ground, x, y);
                    open += s.coverage;
                    energy += s.colour;
                }
            }
            if (open >= 50.) {
                area.add(c.colour - energy / open);
            }
        }
    }
    printf("%d m reconstruction with >=50 m² retained support, %d sites RMS %.6f MAE %.6f\n",
           block * 10, area.n, area.rms(), area.mae());
}

int main(int argc, char **) try {
    TIFFSetWarningHandler(nullptr);
    Fields field;
    int tested = 0;
    for (const auto &c : field.cores) {
        tested += pure(c);
    }
    printf("%zu masked spectral locations. %d high-purity validation sites.\n", field.cores.size(),
           tested);
    for (int block : {3, 5, 8}) {
        std::array<std::vector<Albedo>, 5> faces;
        for (int f = 0; f < 5; f++) {
            faces[f] = fit(field, f, true, block);
        }
        for (bool time : {false, true}) {
            field.connect(time);
            for (float k : {.14f, .28f, .56f, 1.12f}) {
                for (int minimum : {6, 12, 24}) {
                    if ((argc < 2 || block != 3) && (k != .28f || minimum != 12)) {
                        continue;
                    }
                    int groups = field.group(k, minimum);
                    if (time && k == .28f && minimum == 12) {
                        supportError(field, block);
                    }
                    Error base, mean, spatial, nir, split, interior, boundary;
                    for (int f = 0; f < 5; f++) {
                        const auto plots = fit(field, f, false, block);
                        for (auto &c : field.cores) {
                            if (fold(c, block) != f || !pure(c) || c.group < 0 ||
                                plots[c.group].mass < 2.) {
                                continue;
                            }
                            // Require adequate training support for every method.
                            base.add(c.colour - faces[f][c.face].value);
                            mean.add(c.colour - plots[c.group].value);
                            spatial.add(c.colour - local(field, faces[f], c, f, block, false));
                            nir.add(c.colour - local(field, faces[f], c, f, block, true));
                            split.add(c.colour - guided(field, plots, c, f, block).value);
                        }
                    }
                    // Visible discontinuities along retained and cut links. This
                    // measures agreement with the graph's independent channels.
                    for (auto &e : field.edges) {
                        auto &a = field.cores[e.a];
                        auto &b = field.cores[e.b];
                        if (a.group < 0 || b.group < 0 || !pure(a) || !pure(b)) {
                            continue;
                        }
                        (a.group == b.group ? interior : boundary).add(a.colour - b.colour);
                    }
                    printf("%2d m k %.2f minimum %2d time %d groups %3d mapped %4d RMS face %.6f "
                           "zone %.6f local %.6f NIR %.6f final %.6f MAE %.6f interior %d × %.6f "
                           "split %d × %.6f\n",
                           10 * block, k, minimum, time, groups, split.n, base.rms(), mean.rms(),
                           spatial.rms(), nir.rms(), split.rms(), split.mae(), interior.n,
                           interior.rms(), boundary.n, boundary.rms());
                }
            }
        }
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
