#include "aircraftlight_cache.hpp"
#include "../../tests/aircraftlight_check.hpp"
#include <string>
using namespace fly::wyvern::lighting;

namespace {
void write(const char *path, const Model &mesh, const Model &result, uint32_t rays) {
    Header header;
    size_t poses{};
    header.geometry = meshId(mesh, poses);
    header.vertices = uint32_t(result.vertices.size());
    header.rays = rays;
    std::vector<uint32_t> words;
    words.reserve(header.vertices + poses);
    for (const auto &v : result.vertices) {
        words.push_back(std::bit_cast<uint32_t>(v.normal.w));
    }
    for (const auto &v : result.vertices) {
        if (airbrake(v.param.z)) {
            words.push_back(std::bit_cast<uint32_t>(v.param.z));
        }
    }
    header.payload = payloadId(words);
    std::string tmp = std::string(path) + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) {
        throw std::runtime_error("Cannot open temporary light asset");
    }
    bool ok = std::fwrite(&header, sizeof header, 1, f) == 1 &&
              std::fwrite(words.data(), sizeof(uint32_t), words.size(), f) == words.size();
    if (std::fclose(f) != 0 || !ok) {
        throw std::runtime_error("Short aircraft lighting write");
    }
    Model check = mesh;
    if (!lighting::read(check, tmp.c_str())) {
        throw std::runtime_error("Cannot reload light asset");
    }
    for (size_t i = 0; i < check.vertices.size(); i++) {
        if (check.vertices[i].normal.w != result.vertices[i].normal.w ||
            check.vertices[i].param.z != result.vertices[i].param.z) {
            throw std::runtime_error("Light payload failed round-trip");
        }
    }
    if (std::rename(tmp.c_str(), path) != 0) {
        throw std::runtime_error("Cannot publish light asset");
    }
    printf("%s · %zu bytes, %u vertices, %zu articulated vertices, %u rays/probe\n", path,
           sizeof header + words.size() * sizeof(uint32_t), header.vertices, poses, rays);
}
} // namespace

int main(int argc, char **argv) try {
    if (argc < 2 || argc > 3) {
        throw std::runtime_error("pack-aircraftlight output.efa [rays | --check | --cost]");
    }
    auto mesh = build();
    const std::string mode = argc == 3 ? argv[2] : "";
    if (mode == "--check" || mode == "--cost") {
        std::vector<double> times;
        for (int i = 0; i < (mode == "--check" ? 1 : 61); ++i) {
            auto loaded = mesh;
            auto start = std::chrono::steady_clock::now();
            if (!lighting::read(loaded, argv[1])) {
                throw std::runtime_error("Light asset missing or out of date");
            }
            double ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
                    .count();
            times.push_back(ms);
        }
        auto changed = mesh;
        changed.vertices[0].point.x += .0001f;
        if (lighting::read(changed, argv[1])) {
            throw std::runtime_error("Stale vertex cache accepted");
        }
        changed = mesh;
        changed.indices[0] = changed.indices[0] + 1;
        if (lighting::read(changed, argv[1])) {
            throw std::runtime_error("Stale triangle cache accepted");
        }
        std::sort(times.begin(), times.end());
        printf("%zu vertices · exact mesh match, stale inputs rejected · %zu loads, median %.4f, "
               "p95 %.4f, max %.4f ms\n",
               mesh.vertices.size(), times.size(), times[(times.size() - 1) / 2],
               times[(times.size() - 1) * 95 / 100], times.back());
        return 0;
    }
    int rays = mode.empty() ? 128 : std::stoi(mode);
    if (rays < int(AircraftLight::Params{}.rays) || rays > 1024) {
        throw std::runtime_error("Probe ray count outside supported range");
    }
    Gpu gpu;
    gpu.open();
    auto result = mesh;
    auto defaults = AircraftLight::Params{};
    auto cost = evaluate(gpu, result, rays, defaults.probe, defaults.gain, false);
    printf("Live bake · CPU setup %.3f ms · GPU %.3f ms\n", cost.setup, cost.rays);
    write(argv[1], mesh, result, rays);
} catch (const std::exception &e) {

    fprintf(stderr, "%s\n", e.what());
    return 2;
}
