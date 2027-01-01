#include "buffer_dependency.hpp"
#include "erosion.hpp"
#include "lakes.hpp"
#include "pass.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
using namespace fly;

int main() try {
    constexpr uint32_t n = 131072;
    Terrain field;
    // Use real banks, tile boundaries, a skipped tile, two surveyed islands
    // and both integer and transitioning vertices.
    const char *names[] = {"assets/fjord.efh", nullptr, "assets/olden.efh", "assets/fjord.efh"};
    field.load(names, 4);
    Lakes lakes;
    lakes.find(field);
    auto data = field.grades.payload();
    if (!data[0] || data[1] || !data[2] || data[3] != data[0] ||
        field.grades.transport[0] != field.grades.transport[3]) {
        throw std::runtime_error("Tile mask");
    }

    for (int y = 0; y < gridSide; ++y) {
        auto row = field.values.data() + y * field.width;
        if (!std::equal(row, row + gridSide, row + gridSide * 3)) {
            throw std::runtime_error("Mismatched road anchors on a repeated island");
        }
    }
    struct Position {
        float x, y;
    };

    std::vector<Position> probes;
    probes.reserve(n);
    unsigned seed = 47213;
    auto random = [&]() {
        seed = 1664525u * seed + 1013904223u;
        return seed >> 8;
    };
    for (unsigned t : {0, 2}) {
        unsigned active = 0, checked = 0, coded = 0;
        for (unsigned page = 0; page < 1024 * 1024; ++page) {
            if (data[data[t] + page] == 0) {
                continue;
            }
            if (data[data[t] + page] & Grades::band) {
                ++coded;
                // Keep all original road and survey probes. Stratify the
                // additional 1.3M pages across both axes for the GPU pass.
                if ((page & 63u) != ((page >> 6) & 63u)) {
                    continue;
                }
            }
            ++active;
            int x = 4 * (1024 * t + (page % 1024)), y = 4 * (page / 1024);
            for (int j = 0; j < 4; ++j) {
                for (int i = 0; i < 4; ++i) {
                    auto c = erosion::detail::read(field, x + i, y + j, 0., lakes.water);
                    auto [lo, hi] = std::minmax_element(c.h.begin(), c.h.end());
                    for (int k = 0; k < 16; k++) {
                        double h = c.sample(.25 * (k % 4), .25 * (k / 4));
                        if (!(h >= *lo - 1e-6 && h <= *hi + 1e-6)) {
                            throw std::runtime_error("Grade escaped cell bounds");
                        }
                        checked++;
                    }
                }
            }
            // Alternate quarter-cell controls and morph positions.
            float scale = (active & 1) ? .25f : 1.f / 4096.f;
            probes.push_back(
                {x + (random() % int(4 / scale)) * scale, y + (random() % int(4 / scale)) * scale});
        }
        if (coded < 500000) {
            throw std::runtime_error("Missing regional coverage");
        }
        printf("Region %u · %u coded pages, %u pages sampled, %u bounded vertices\n", t, coded,
               active, checked);
    }
    if (probes.size() < 75000 || probes.size() > n) {
        throw std::runtime_error("Grade coverage");
    }
    while (probes.size() < n) {
        probes.push_back({float(random() % (field.width - 2)) + .125f,
                          float(random() % (field.height - 2)) + .375f});
    }
    Gpu gpu;
    gpu.open();
    Buffer input, result, grades;
    Image heights, wet;
    heights.upload(gpu, {uint32_t(field.width), uint32_t(field.height)}, VK_FORMAT_R16_UNORM,
                   field.values.data(), field.values.size() * 2);
    wet.upload(gpu, heights.extent, VK_FORMAT_R8_UNORM, lakes.water.data(), lakes.water.size());
    input.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, probes.data(),
                 probes.size() * sizeof(Position));
    grades.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, data.data(), data.size_bytes());
    result.create(gpu, sizeof(F4) * n, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    auto frame = relativeGrid(field, {48125, 12212, 243});
    Pass pass;
    pass.compute(gpu, "gradecheck.comp",
                 {texture(heights, gpu.linear), texture(wet, gpu.linear), storage(input),
                  storage(result), storage(grades)},
                 sizeof frame);
    auto cmd = gpu.begin();
    pass.bind(cmd, 0, &frame);
    vkCmdDispatch(cmd, n / 64, 1, 1);
    bufferDependency(cmd, result, 0, result.size, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                     VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                     VK_ACCESS_2_HOST_READ_BIT);
    gpu.finish(cmd);
    auto r = static_cast<const F4 *>(result.ptr);
    double maxZ = 0., maxSlope = 0., escape = 0.;
    for (size_t i = 0; i < n; ++i) {
        auto p = probes[i];
        auto s = erosion::surface(field, field.origin.x + p.x * gridStep,
                                  field.origin.y + p.y * gridStep, lakes.water);
        if (!std::isfinite(r[i].x + r[i].y + r[i].z + r[i].w)) {
            throw std::runtime_error("Non-finite grading");
        }
        maxZ = std::max({maxZ, std::abs(s.height - r[i].x), std::abs(s.height - r[i].w)});
        maxSlope = std::max(maxSlope, std::hypot(s.dx - r[i].y, s.dy - r[i].z));
        int a = int(p.x) + int(p.y) * field.width;
        auto at = [&](int k) { return altitude(field.values[a + k]); };
        auto [lo, hi] = std::minmax({at(0), at(1), at(field.width), at(field.width + 1)});
        escape = std::max({escape, s.height - hi, lo - s.height});
    }
    printf("%u road and terrain probes · height %.6f m, gradient %.6f, envelope violation %.6f m, "
           "%zu bytes\n",
           n, maxZ, maxSlope, escape, data.size_bytes());
    if (maxZ > .002 || maxSlope > .004 || escape > .0001) {
        throw std::runtime_error("Earthwork parity or bounds");
    }
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 1;
}
