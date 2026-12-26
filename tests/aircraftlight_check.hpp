#pragma once
#include "aircraftlight.hpp"
#include "frames.hpp"
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
using namespace fly;
using namespace fly::wyvern;

namespace {
F4 unpackLight(float v) {
    auto u = std::bit_cast<uint32_t>(v);
    return {(int(u >> 8 & 255) - 128) / 508.f, (int(u >> 16 & 255) - 128) / 508.f,
            (int(u >> 24) - 64) / 248.f, float(u & 255) / 255.f};
}

inline F4 unpackBrake(float v) {
    uint32_t u = uint32_t((v - std::floor(v)) * 524288.f) - 1u;
    return {(int(u >> 10 & 7) - 3) / 12.f, (int(u >> 13 & 7) - 3) / 12.f,
            (int(u >> 16 & 7) - 3) / 12.f, float(u & 63) / 63.f};
}

inline float unpackMidpoint(float v) {
    uint32_t u = uint32_t((v - std::floor(v)) * 524288.f) - 1u;
    return float((u>>6)&15)/15.f;
}

struct Report {
    double setup{}, rays{};
};

inline Report evaluate(const Gpu &gpu, Model &mesh, unsigned count, float probe, float gain,
                       bool verbose) {
    Buffer geometry, copy;
    VkDeviceSize bytes = mesh.vertices.size() * sizeof(Vertex);
    geometry.upload(gpu, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                    mesh.vertices.data(), bytes);
    copy.create(gpu, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    auto start = std::chrono::steady_clock::now();
    AircraftLight light;
    light.params.rays = count;
    light.params.probe = probe;
    light.params.gain = gain;
    light.create(gpu, mesh, geometry);
    double setup =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    Frame frame;
    frame.create(gpu, 0);
    auto cmd = frame.begin();
    light.record(cmd);
    frame.mark("light");
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    b.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    b.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
    VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    d.memoryBarrierCount = 1;
    d.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &d);
    VkBufferCopy region{0, 0, bytes};
    vkCmdCopyBuffer(cmd, geometry.handle, copy.handle, 1, &region);
    frame.submit();
    frame.wait();
    auto vertices = static_cast<Vertex *>(copy.ptr);
    double total = 0, stats[64][3]{};
    for (size_t i = 0; i < mesh.vertices.size(); i++) {
        auto &v = mesh.vertices[i];
        float f = vertices[i].normal.w;
        F4 s = unpackLight(f);
        if (!std::isnormal(f) || s.w > v.normal.w + .002 || s.w < 0) {
            throw std::runtime_error("invalid light encoding");
        }
        float part = vertices[i].param.z;
        if (v.param.z >= 15.f && v.param.z < 19.f) {
            if (!(part > v.param.z && part < v.param.z + 1.f) ||
                unpackBrake(part).w > v.normal.w + .008 || unpackMidpoint(part)>v.normal.w+.034) {
                throw std::runtime_error("invalid brake light encoding");
            }
        } else if (part != v.param.z) {
            throw std::runtime_error("unexpected part metadata change");
        }
        v.param.z = part;
        v.normal.w = f;
        int m = int(v.point.w);
        total += s.w;
        if (m >= 0 && m < 64) {
            stats[m][0] += s.w;
            stats[m][1]++;
            if (s.w < .01) {
                stats[m][2]++;
            }
        }
    }
    const auto &p = light.params;
    if (verbose) {
        printf("%u nodes %u faces %u vertices %u rays, scratch %.3f + %.3f MiB, visibility %.4f, "
               "CPU setup %.3f ms, GPU %.3f ms (%.1f MRays/s)\n",
               p.nodes / 2, p.faces, p.vertices, p.rays, light.hierarchy.size / 1048576.,
               light.samples.size / 1048576., total / p.vertices, setup, frame.report.ms[0],
               3. * p.rays * p.faces / frame.report.ms[0] / 1000.);
        for (int i = 0; i < 64; i++) {
            if (stats[i][1]) {
                printf("mat %d %.0f vertices mean %.4f black %.1f%%\n", i, stats[i][1],
                       stats[i][0] / stats[i][1], 100. * stats[i][2] / stats[i][1]);
            }
        }
    }
    return {setup, frame.report.ms[0]};
}
} // namespace
