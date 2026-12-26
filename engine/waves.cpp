#include "waves.hpp"
#include "wind.modes.hpp"

namespace fly::water {
namespace {
constexpr VkDeviceSize bytes = sizeof(F4) * bands * plane;

struct WaveTime {
    uint32_t whole;
    float part;
};

struct Forcing {
    F4 phase, sine, cosine;
};

constexpr int inputs = atmosphere::Gusts::bands * 3;
static_assert(inputs == 72);
constexpr VkDeviceSize forcingStride = (inputs * sizeof(Forcing) + 255) & ~VkDeviceSize(255);

void gusts(Forcing *out, Point eye, GridFrame grid, Breeze wind, V3 drift) {
    static const atmosphere::Gusts basis{};
    V3 d = unit({wind.direction.x, wind.direction.y, 0.}, east);
    V3 side = cross(zenith, d);
    // All three clip levels share the nearest 64 m world-grid anchor.
    // Keep absolute phase in double and only send the fractional cycle.
    auto offset = [](double x) { return x - 64. * std::floor((x + 32.) / 64.); };
    V3 centre{eye.x - grid.eye.x - offset(grid.anchor.x * grid.eye.w),
              eye.y - grid.eye.y - offset(grid.anchor.y * grid.eye.w), 10.};
    V3 pos{dot(centre, d), dot(centre, side), centre.z};
    double travel = dot(drift, d);
    // Plant rate per (m/s)^2 at 26 rad/m, bracketed by adjacent decades.
    // The geometric spacing lets the fragment stage reuse two poles.
    constexpr double rate = .00115469702;
    constexpr double beta[]{.1 * rate, rate, 10. * rate};
    for (int i = 0; i < inputs; i++) {
        auto &m = basis.modes[i];
        V3 k = d * m.cycles.x + side * m.cycles.y;
        double phase = m.phase + dot(m.cycles, pos) + m.drift * travel;
        double s = m.sine.x, c = m.cosine.x;
        double a[3], b[3];
        for (int j = 0; j < 3; j++) {
            // Exact steady periodic solution of dy/dt = beta * (u-y).
            double r = 2. * pi * m.drift / (beta[j] * std::max(wind.speed, 1.e-6));
            double f = 1. / (1. + r * r);
            a[j] = (s + r * c) * f;
            b[j] = (c - r * s) * f;
        }
        out[i] = {
            pack({k.x, k.y, std::remainder(phase, 1.)}, std::max(std::abs(k.x), std::abs(k.y))),
            pack({a[0], a[1], a[2]}, s), pack({b[0], b[1], b[2]}, c)};
    }
}

void memory(VkCommandBuffer cmd, VkAccessFlags2 source, VkAccessFlags2 target, bool host = false) {
    VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
    b.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.srcAccessMask = source;
    b.dstStageMask = host ? VK_PIPELINE_STAGE_2_HOST_BIT : VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    b.dstAccessMask = target;
    VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
    dep.memoryBarrierCount = 1;
    dep.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &dep);
}
} // namespace

void Waves::create(const Gpu &gpu, const Spectrum &spectrum, bool inspect) {
    seed.upload(gpu, {N, N * bands}, VK_FORMAT_R32G32B32A32_SFLOAT, spectrum.modes.data(), bytes);
    rows.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, false);
    surface.create(gpu, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, inspect);
    first.compute(gpu, "waves_x.comp", {texture(seed, gpu.nearest), storage(rows)},
                  sizeof(WaveTime));
    last.compute(gpu, "waves_y.comp", {storage(rows), storage(surface)});
}

void Waves::transform(VkCommandBuffer cmd, double seconds, bool inspect) {
    // Only the low 32 bits of integer time contribute to the fractional
    // cycle. A signed intermediate keeps negative replay times valid.
    double whole = std::floor(seconds);
    WaveTime t{uint32_t(int64_t(std::fmod(whole, 0x1p32))), float(seconds - whole)};
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_READ_BIT, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT);
    first.bind(cmd, 0, &t);
    vkCmdDispatch(cmd, N, bands, 1);
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, VK_ACCESS_2_SHADER_STORAGE_READ_BIT);
    last.bind(cmd, 0);
    vkCmdDispatch(cmd, N, bands, 1);
    memory(cmd, VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT,
           inspect ? VK_ACCESS_2_HOST_READ_BIT : VK_ACCESS_2_SHADER_STORAGE_READ_BIT, inspect);
}
} // namespace fly::water

namespace fly::water {
void Filters::create(const Gpu &gpu, const Buffer &values) {
    map.create(gpu, {N, N}, VK_FORMAT_R16G16B16A16_SFLOAT,
               VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT |
                   VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
               levels, 1, layers);
    forcing.create(gpu, forcingStride * framesInFlight, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
    auto mip = [&](uint32_t i) { return targets[i].target(map, i); };
    reduce.compute(
        gpu, "wave_filter.comp",
        {storage(values), mip(0), mip(1), mip(2), mip(3), mip(4), uniform(forcing, forcingStride)});
}

void Filters::update(VkCommandBuffer cmd, uint32_t frame, Point eye, GridFrame grid, Breeze wind,
                     V3 drift) {
    auto dst = static_cast<char *>(forcing.ptr) + frame * forcingStride;
    gusts(reinterpret_cast<Forcing *>(dst), eye, grid, wind, drift);
    map.transition(cmd, storeOnly);
    reduce.bind(cmd, frame);
    vkCmdDispatch(cmd, N / 16, N / 16, layers);
    map.transition(cmd, sampled);
}
} // namespace fly::water
