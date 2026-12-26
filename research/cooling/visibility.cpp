#include "cooling.hpp"
#include "../aircraftlight/oracle.hpp"
#include <fstream>
#include <string_view>

namespace {
// Evaluate the GPU bake with every geometric cap lifted. Quantization is
// monotone, so applying any lower cap to that byte gives the same scalar
// visibility as a second bake. This does not test the packed first moment.
void bake(Model mesh, const char *path) {
    for (auto &v : mesh.vertices) {
        v.normal.w = 1;
    }
    Gpu gpu;
    gpu.open();
    AircraftLight::Params opts;
    evaluate(gpu, mesh, opts.rays, opts.probe, opts.gain, false);
    std::ofstream out(path, std::ios::binary);
    for (auto &v : mesh.vertices) {
        out.put(char(std::lround(255 * unpackLight(v.normal.w).w)));
    }
    if (!out) {
        throw std::runtime_error("Could not save visibility");
    }
    std::printf("GPU bake, %u rays per probe\n", opts.rays);
}

double reference(const CpuTree &tree, V3 p, V3 normal, double shift) {
    V3 u = unit(cross(normal, std::abs(normal.z) < .7 ? zenith : east)), v = cross(normal, u);
    constexpr int n = 2048;
    int hits = 0;
    for (int i = 0; i < n; ++i) {
        double f = (i + .5) / n, phi = (i + shift) * 2.399963229728653;
        V3 d = normal * std::sqrt(1. - f) + (u * std::cos(phi) + v * std::sin(phi)) * std::sqrt(f);
        hits += tree.hit({p, d, {1. / d.x, 1. / d.y, 1. / d.z}});
    }
    return 1. - double(hits) / n;
}

struct Result {
    Metric direct, capped, capOnly;

    void print(const char *label) const {
        if (!direct.n) {
            return;
        }
        std::printf("%-10s %4zu     %.4f  %+.4f     %.4f  %+.4f     %.4f  %+.4f\n", label, direct.n,
                    direct.rmse(), direct.bias(), capped.rmse(), capped.bias(), capOnly.rmse(),
                    capOnly.bias());
    }
};

void assess(const Model &m, const char *path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> data(m.vertices.size());
    if (!in.read(reinterpret_cast<char *>(data.data()), data.size()) || in.peek() != EOF) {
        throw std::runtime_error("Bake again with the same mesh");
    }
    Builder local;
    cooling(local);
    auto first =
        std::search(m.vertices.begin(), m.vertices.end(), local.vertices.begin(),
                    local.vertices.end(), [](auto &x, auto &y) {
                        return x.point.w == y.point.w && norm2(x.point.xyz() - y.point.xyz()) == 0;
                    });
    if (first == m.vertices.end()) {
        throw std::runtime_error("Missing installation");
    }
    size_t base = first - m.vertices.begin();
    CpuTree tree(m);
    std::array<Result, 6> groups{};
    auto moving = std::find_if(local.vertices.begin(), local.vertices.end(),
                               [](auto &v) { return v.param.z != 0; });
    std::vector<Result> rows((moving - local.vertices.begin()) / 64);
    for (size_t i = 0; i < local.indices.size(); i += 3) {
        uint32_t firstIndex = local.indices[i];
        auto &a = local.vertices[firstIndex];
        int row = firstIndex / 64;
        bool annular = row < int(rows.size());
        if (annular ? firstIndex % 8 != 3 : (i / 3) % 7 != 2) {
            continue;
        }
        int group = annular            ? (row < 6    ? 0
                                          : row < 15 ? 1
                                                     : 2)
                    : a.point.y > 3.   ? 3
                    : a.point.z < -.30 ? 4
                                       : 5;
        auto &b = local.vertices[local.indices[i + 1]], &c = local.vertices[local.indices[i + 2]];
        V3 p = a.point.xyz(), q = b.point.xyz(), r = c.point.xyz();
        V3 facet = unit(cross(q - p, r - p));
        V3 normal = unit(a.normal.xyz() + b.normal.xyz() + c.normal.xyz());
        double truth = reference(tree, (p + q + r) / 3. + facet * .000004, normal, double(i) / 271);
        // Underlying support faces can be completely buried by the shell.
        // Leave those out of an exterior-appearance comparison.
        if (truth == 0.) {
            continue;
        }
        double direct = 0, capOnly = 0, capped = 0;
        for (int j = 0; j < 3; j++) {
            size_t k = base + local.indices[i + j];
            double d = data[k] / 255., bound = std::round(m.vertices[k].normal.w * 255) / 255.;
            direct += d / 3.;
            capOnly += bound / 3.;
            capped += std::min(bound, d) / 3.;
        }
        auto record = [&](Result &res) {
            res.direct.add(direct - truth);
            res.capped.add(capped - truth);
            res.capOnly.add(capOnly - truth);
        };
        record(groups[group]);
        if (annular) {
            record(rows[row]);
        }
    }
    std::puts("part        probes     GPU           GPU + bound        bound");
    std::puts("                    RMSE    bias      RMSE    bias      RMSE    bias");
    const char *names[]{"lip", "internal", "shaft", "hardware", "cooler", "aux"};
    for (size_t j = 0; j < groups.size(); ++j) {
        groups[j].print(names[j]);
    }
    for (size_t j = 0; j < rows.size(); ++j) {
        rows[j].print(std::to_string(j).c_str());
    }
}
} // namespace

int main(int argc, char **argv) try {
    if (argc != 3) {
        throw std::runtime_error("cooling-light bake|check transfer.bin");
    }
    if (std::string_view(argv[1]) == "bake") {
        bake(build(), argv[2]);
    } else if (std::string_view(argv[1]) == "check") {
        assess(build(), argv[2]);
    } else {
        throw std::runtime_error("expected bake or check");
    }
} catch (const std::exception &e) {

    std::fprintf(stderr, "%s\n", e.what());
    return 2;
}
