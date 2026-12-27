#pragma once
#include "spectacles.hpp"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace fly::wyvern::portrait {
// Eye-centred hundredths of a millimetre. The same scaffold carries
// arbitrary fitted positions, normals and linear RGB reflectance.
struct Header {
    char magic[8];
    uint32_t samples, triangles;
};

constexpr uint8_t throat = 33;

struct Sample {
    int16_t p[3], n[3];
    uint8_t rgb[3], kind;
};

static_assert(sizeof(Sample) == 16 && sizeof(Header) == 16);

struct Asset {
    std::vector<Sample> samples;
    std::vector<uint16_t> indices;

    bool read(const char *path, bool optional = false) {
        auto close = [](FILE *in) { std::fclose(in); };
        std::unique_ptr<FILE, decltype(close)> f(std::fopen(path, "rb"), close);
        if (!f && optional && errno == ENOENT) {
            return false;
        }
        if (!f) {
            throw std::runtime_error(std::string("Cannot open pilot mesh ") + path);
        }
        Header h{};
        auto require = [&](bool ok) {
            if (!ok) {
                throw std::runtime_error(std::string("Invalid pilot mesh ") + path);
            }
        };
        require(fread(&h, sizeof h, 1, f.get()) == 1 &&
                std::string_view(h.magic, 8) == "EFHEAD01" && h.samples > 0 &&
                h.samples <= UINT16_MAX && h.triangles && h.triangles <= 4 * h.samples);
        samples.resize(h.samples);
        indices.resize(h.triangles * 3);
        require(fread(samples.data(), sizeof(Sample), samples.size(), f.get()) == samples.size() &&
                fread(indices.data(), sizeof(uint16_t), indices.size(), f.get()) ==
                    indices.size() &&
                fgetc(f.get()) == EOF && !ferror(f.get()));
        for (const auto &s : samples) {
            float n2 = float(s.n[0]) * s.n[0] + float(s.n[1]) * s.n[1] + float(s.n[2]) * s.n[2];
            require(
                (s.kind == complexion || s.kind == hair || s.kind == cornea || s.kind == throat) &&
                std::abs(n2 - 32767.f * 32767.f) < 131072.f && std::abs(s.p[0]) < 15000 &&
                s.p[1] > -22000 && s.p[1] < 8600 && s.p[2] > -18000 && s.p[2] < 18000);
        }
        for (size_t i = 0; i < indices.size(); i += 3) {
            unsigned a = indices[i], b = indices[i + 1], c = indices[i + 2];
            require(std::max({a, b, c}) < samples.size() && samples[a].kind == samples[b].kind &&
                    samples[a].kind == samples[c].kind);
        }
        return true;
    }

    void write(Vertex *out) const {
        auto linear = [](uint8_t channel) { return (channel * channel) * (1.f / 65025.f); };
        for (const auto &s : samples) {
            V3 p{double(s.p[0]), double(s.p[1]), double(s.p[2])};
            V3 n{double(s.n[0]), double(s.n[1]), double(s.n[2])};
            bool neck = s.kind == throat;
            out->point = pack(eye + p * .00001, neck ? uint8_t(complexion) : s.kind);
            out->normal = pack(unit(n), out->normal.w);
            out->param = {linear(s.rgb[0]), linear(s.rgb[1]), neck ? 6.25f : 6.f, linear(s.rgb[2])};
            ++out;
        }
    }
};

inline void append(Model &mesh) {
    Asset a;
    a.read("assets/aviator.efp");
    mesh.headBegin = mesh.vertices.size();
    mesh.headCount = a.samples.size();
    mesh.vertices.resize(mesh.headBegin + mesh.headCount, Vertex{{}, {0, 0, 0, 1}, {}});
    a.write(mesh.vertices.data() + mesh.headBegin);
    mesh.indices.reserve(mesh.indices.size() + a.indices.size());
    for (auto i : a.indices) {
        mesh.indices.push_back(mesh.headBegin + i);
    }
}

// Read the optional local override only in the renderer, *after* binding
// the common per-vertex irradiance cache. Offline packers see the stock
// model. Reject incompatible topology before changing a single vertex.
inline bool fit(Model &mesh, const char *path, bool optional = false) {
    Asset a;
    if (!a.read(path, optional)) {
        return false;
    }
    auto first = mesh.headBegin;
    bool ok = mesh.headCount == a.samples.size() && mesh.faceEnd == mesh.hull + a.indices.size() &&
              mesh.faceEnd <= mesh.pilot && mesh.pilot <= mesh.indices.size() &&
              first + a.samples.size() <= mesh.vertices.size();
    if (ok) {
        for (size_t i = 0; i < a.indices.size(); ++i) {
            ok &= (mesh.indices[mesh.hull + i] == first + a.indices[i]);
        }
        for (size_t i = 0; i < a.samples.size(); ++i) {
            auto &v = mesh.vertices[first + i];
            auto kind = v.param.z == 6.25f ? throat : uint8_t(v.point.w);
            ok &= (kind == a.samples[i].kind);
        }
    }
    if (!ok) {
        throw std::runtime_error("Mismatched pilot topology");
    }
    auto supports = spectacles::flex(mesh);
    a.write(mesh.vertices.data() + first);
    spectacles::conform(mesh, supports);
    return true;
}

inline void personalize(Model &mesh) {
    if (!mesh.headCount) {
        return;
    }
    try {
        if (auto *file = std::getenv("FLY_PILOT"); file && *file) {
            if (std::string_view(file) != "default") {
                fit(mesh, file);
            }
            return;
        }
        std::string base;
        if (auto *dir = std::getenv("XDG_DATA_HOME"); dir && *dir == '/') {
            base = dir;
        } else if (auto *home = std::getenv("HOME"); home && *home) {
            base = std::string(home) + "/.local/share";
        } else {
            return;
        }
        fit(mesh, (base + "/explorafly3/pilot.efp").c_str(), true);
    } catch (const std::runtime_error &e) {
        std::fprintf(stderr, "%s. Using the standard pilot.\n", e.what());
    }
}
} // namespace fly::wyvern::portrait
