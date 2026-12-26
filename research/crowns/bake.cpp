#include "clearance.hpp"
#include <cstdio>
#include <chrono>
#include <memory>
#include "crowns-format.hpp"

namespace {
using namespace treetops;

bool before(Crown a, Crown b) {
    if (page(a) != page(b)) {
        return page(a) < page(b);
    }
    if (a.y != b.y) {
        return a.y < b.y;
    }
    return a.x < b.x;
}

struct Distribution {
    double sum = 0, sq = 0;
    std::vector<float> sample;

    void add(float v) {
        sum += v;
        sq += double(v) * v;
        sample.push_back(v);
    }

    void print(const char *label) {
        if (sample.empty()) {
            return;
        }
        std::sort(sample.begin(), sample.end());
        auto q = [&](double f) { return sample[size_t(f * (sample.size() - 1))]; };
        printf("%14s n %6zu · mean %7.3f rms %7.3f min %7.3f p10 %7.3f p50 %7.3f p90 %7.3f p99 "
               "%7.3f max %7.3f\n",
               label, sample.size(), sum / sample.size(), std::sqrt(sq / sample.size()), q(0),
               q(.1), q(.5), q(.9), q(.99), q(1));
    }
};

void summary(const Input &data, std::span<const Crown> out) {
    if (out.empty()) {
        throw std::runtime_error("No peaks detected");
    }
    Distribution h, r, z, s, nd, err, pg, abs, footprint, bins[7], triangles[3];
    int last = -1, np = 0;
    for (const Crown c : out) {
        float x = (c.x + .5f) / 16, y = (c.y + .5f) / 16;
        float height = c.height / 6.f, radius = c.radius / 32.f;
        int a = int(x - .5f), b = int(y - .5f);
        const auto *p = data.map.ground.data() + a + b * source::N;
        auto row = [&](int i) { return p[i] + (x - a - .5f) * (p[i + 1] - p[i]); };
        float base = row(0) + (y - b - .5f) * (row(source::N) - row(0)) - sea;
        p = data.map.ground.data() + int(x) + int(y) * source::N;
        float grade = std::hypot(p[2] - p[-2], p[2 * source::N] - p[-2 * source::N]) * .25f;
        float floor = data.field.elevation(x + west, y + south);
        h.add(height);
        r.add(radius);
        z.add(floor);
        s.add(grade);
        nd.add(data.ndvi(int(x), int(y)));
        err.add(floor - base);
        abs.add(std::abs(floor - base));
        footprint.add(radius / height);
        // The current 10 m terrain is bilinear between nodes. Mesh triangles
        // split across the SW-to-NE diagonal. Evaluate the absolute support gap
        // analytically using the mixed difference of those four nodes.
        float ix = (x + west) / 10.f, iy = (y + south) / 10.f;
        auto q = data.field.values.data() + (2048 + int(ix)) + (2048 + int(iy)) * source::N;
        float mixed = (q[0] - q[1] - q[source::N] + q[source::N + 1]) / 16.f;
        for (int level = 0; level < 3; level++) {
            int split = 4 >> level;
            float u = ix * split - int(ix * split), v = iy * split - int(iy * split);
            triangles[level].add(std::abs(mixed * (std::min(u, v) - u * v) / (split * split)));
        }
        bins[std::min(6, int(height / 5))].add(radius);
        if (last != page(c)) {
            if (np > 0) {
                pg.add(np);
            }
            np = 0;
            last = page(c);
        }
        ++np;
    }
    pg.add(np);
    for (auto [m, name] :
         std::array<std::pair<Distribution *, const char *>, 9>{{{&h, "height"},
                                                                 {&r, "radius"},
                                                                 {&z, "terrain"},
                                                                 {&s, "grade"},
                                                                 {&nd, "NDVI"},
                                                                 {&err, "base error"},
                                                                 {&abs, "base |error|"},
                                                                 {&pg, "per page"},
                                                                 {&footprint, "radius/height"}}}) {
        m->print(name);
    }
    triangles[0].print("2.5 m |gap|");
    triangles[1].print("5 m |gap|");
    triangles[2].print("10 m |gap|");
    for (int i = 0; i < 7; i++) {
        bins[i].print(("R if H " + std::to_string(5 * i) + "+").c_str());
    }
}

void write(const char *path, std::span<const Crown> out) {
    auto close = [](FILE *fp) { std::fclose(fp); };
    std::unique_ptr<FILE, decltype(close)> f(fopen(path, "wb"), close);
    fly::crown_file::Header header;
    header.count = uint32_t(out.size());
    header.checksum = fly::crown_file::checksum(out);
    if (!f || fwrite(&header, sizeof header, 1, f.get()) != 1 ||
        fwrite(out.data(), sizeof(Crown), out.size(), f.get()) != out.size() ||
        fclose(f.release())) {
        throw std::runtime_error("Can't write crown asset");
    }
    printf("%s · %zu crowns · %zu bytes CRC32C %08x\n", path, out.size(),
           sizeof header + out.size_bytes(), header.checksum);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 4) {
        throw std::runtime_error("Usage: crown-bake output.efc [entry.tsv [roads.efl]]");
    }
    TIFFSetWarningHandler(nullptr);
    Input data;
    std::vector<Crown> out;
    out.reserve(600000);
    auto start = std::chrono::steady_clock::now();
    for (int y = 0; y < source::N; y += block) {
        for (int x = 0; x < source::N; x += block) {
            auto rows = detect(data, x, y, Method::envelope);
            out.insert(out.end(), rows.begin(), rows.end());
        }
    }
    Clearances checks(argc > 2 ? argv[2] : nullptr, argc > 3 ? argv[3] : "assets/lanes.efl");
    std::erase_if(out, [&](Crown c) { return checks.erase(c, data.field); });
    printf("Excluded %d roofs, %d landings, %d approaches, %d road and %d shoreline roots\n",
           checks.roofs, checks.porches, checks.approaches, checks.roads, checks.shores);
    auto finish = std::chrono::steady_clock::now();
    printf("detection %.2f ms\n",
           std::chrono::duration<double, std::milli>(finish - start).count());
    std::sort(out.begin(), out.end(), before);
    summary(data, out);
    write(argv[1], out);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
