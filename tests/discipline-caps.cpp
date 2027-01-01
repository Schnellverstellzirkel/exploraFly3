#include "host.hpp"
#include "regional.hpp"
#include "renderer.hpp"
#include "scene.hpp"
#include "wateroptics.hpp"
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <type_traits>

using namespace fly;

namespace {
// Inspect only type traits. No Vulkan handles are copied to run this check.
template <class T> bool unique(const char *name) {
    constexpr bool construction =
        std::is_copy_constructible_v<T> || std::is_move_constructible_v<T>;
    constexpr bool assignment = std::is_copy_assignable_v<T> || std::is_move_assignable_v<T>;
    if (construction || assignment) {
        std::printf("owner %-9s constructible=%d assignable=%d\n", name, construction, assignment);
    }
    return !construction && !assignment;
}

bool owners() {
    bool ok = true;
    ok &= unique<Gpu>("Gpu");
    ok &= unique<Buffer>("Buffer");
    ok &= unique<Image>("Image");
    ok &= unique<Pass>("Pass");
    ok &= unique<Mip>("Mip");
    ok &= unique<Frame>("Frame");
    ok &= unique<Frames>("Frames");
    ok &= unique<Host>("Host");
    ok &= unique<Renderer>("Renderer");
    if (ok) {
        std::puts("Vulkan owners reject construction and assignment from other owners");
    }
    return ok;
}

// Names follow the GLSL declaration. Derive byte offsets from the C++ types
// used by the renderer so the SPIR-V checker needs no copy of their layout.
void layout() {
    static_assert(std::is_standard_layout_v<Uniforms>);
    const auto scene = [](const char *name, size_t offset) {
        std::printf("SceneBlock %s %zu\n", name, offset);
    };
    constexpr auto sky = offsetof(Uniforms, sky);
    scene("lens", sky + offsetof(SkyFrame, lens));
    scene("sun", sky + offsetof(SkyFrame, sun));
    scene("direct", sky + offsetof(SkyFrame, direct));
    scene("ambient", sky + offsetof(SkyFrame, ambient));
    scene("grid", offsetof(Uniforms, grid));
    scene("options", offsetof(Uniforms, options));
    scene("sweep", offsetof(Uniforms, sweep));
    scene("mirrorLens", offsetof(Uniforms, mirrorLens));
    scene("waterBands", offsetof(Uniforms, waves));
    scene("waterPhase", offsetof(Uniforms, phase));
    scene("wingCentre", offsetof(Uniforms, wingCentre));
    scene("lightX", offsetof(Uniforms, lightX));
    scene("lightY", offsetof(Uniforms, lightY));
    scene("weather", offsetof(Uniforms, weather));
    scene("regions", offsetof(Uniforms, regions));
    scene("breeze", offsetof(Uniforms, breeze));
    scene("cloudBeam", offsetof(Uniforms, cloudBeam));
    scene("cloudDiffuse", offsetof(Uniforms, cloudDiffuse));
    scene("groveCentre", offsetof(Uniforms, groveCentre));
    scene("groveX", offsetof(Uniforms, groveX));
    scene("groveY", offsetof(Uniforms, groveY));
    scene("standBeam", offsetof(Uniforms, standBeam));
    constexpr auto tilt = offsetof(Uniforms, tilt);
    scene("tiltHorizon", tilt + offsetof(SkyTilt, horizon));
    scene("tiltFirst", tilt + offsetof(SkyTilt, first));
    scene("tiltSlope", tilt + offsetof(SkyTilt, slope));
    scene("tiltSecond", tilt + offsetof(SkyTilt, second));
    scene("tiltRadial", tilt + offsetof(SkyTilt, radial));
    scene("tiltBend", tilt + offsetof(SkyTilt, bend));
    scene("tiltQuad", tilt + offsetof(SkyTilt, quad));
    constexpr auto pilot = offsetof(Uniforms, pilot);
    scene("pilotHead", pilot + offsetof(PilotFrame, cranium));
    scene("pilotHeadShift", pilot + offsetof(PilotFrame, headShift));
    scene("pilotChest", pilot + offsetof(PilotFrame, chest));
    scene("pilotTrunkShift", pilot + offsetof(PilotFrame, trunkShift));
    scene("pilotEyes", pilot + offsetof(PilotFrame, eyes));
    scene("forestBed", offsetof(Uniforms, forestBed));
    scene("bedX", offsetof(Uniforms, bedX));
    scene("bedY", offsetof(Uniforms, bedY));
    scene("jointPages", offsetof(Uniforms, jointPages));
    scene("ridgeRight", offsetof(Uniforms, ridge) + offsetof(RidgeFrame, right));
    scene("ridgeUp", offsetof(Uniforms, ridge) + offsetof(RidgeFrame, up));
    scene("ridgeCentre", offsetof(Uniforms, ridge) + offsetof(RidgeFrame, centre));
    scene("ridgeOffset", offsetof(Uniforms, ridge) + offsetof(RidgeFrame, offset));
    scene("ridgeSlabs", offsetof(Uniforms, ridge) + offsetof(RidgeFrame, slabs));
    std::printf("Lens right %zu\nLens forward %zu\nLens up %zu\nLens offset %zu\n",
                offsetof(Lens, right), offsetof(Lens, forward), offsetof(Lens, up),
                offsetof(Lens, offset));
    std::printf("GridFrame anchor %zu\nGridFrame eye %zu\n", offsetof(GridFrame, anchor),
                offsetof(GridFrame, eye));
}

// Query actual usage combinations. No large images are allocated for these probes.
constexpr auto upload = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
constexpr auto compute = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
constexpr auto readable = compute | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
constexpr auto linear = VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
constexpr auto bgra = VK_FORMAT_FEATURE_2_STORAGE_READ_WITHOUT_FORMAT_BIT |
                      VK_FORMAT_FEATURE_2_STORAGE_WRITE_WITHOUT_FORMAT_BIT |
                      VK_FORMAT_FEATURE_2_STORAGE_IMAGE_BIT;

VkFormatFeatureFlags2 flags(VkPhysicalDevice device, VkFormat format) {
    VkFormatProperties3 props{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
    VkFormatProperties2 info{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &props};
    vkGetPhysicalDeviceFormatProperties2(device, format, &info);
    return props.optimalTilingFeatures;
}

struct Probe {
    const char *name;
    VkFormat format;
    VkImageUsageFlags usage;
    VkFormatFeatureFlags2 extra;
    VkExtent3D size;
    uint32_t levels = 1, layers = 1;
};

bool check(VkPhysicalDevice device, const Probe &probe) {
    VkImageFormatProperties props{};
    const auto type = probe.size.depth > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    auto result = vkGetPhysicalDeviceImageFormatProperties(
        device, probe.format, type, VK_IMAGE_TILING_OPTIMAL, probe.usage, 0, &props);
    if (result != VK_ERROR_FORMAT_NOT_SUPPORTED) {
        VK_TRY(result);
    }
    const auto missing = probe.extra & ~flags(device, probe.format);
    const bool ok = result == VK_SUCCESS && !missing && props.maxExtent.width >= probe.size.width &&
                    props.maxExtent.height >= probe.size.height &&
                    props.maxExtent.depth >= probe.size.depth &&
                    props.maxMipLevels >= probe.levels && props.maxArrayLayers >= probe.layers &&
                    (props.sampleCounts & VK_SAMPLE_COUNT_1_BIT);
    if (!ok) {
        std::printf("unsupported %s (result %d, missing flags 0x%llx, max %ux%ux%u, levels %u, "
                    "layers %u)\n",
                    probe.name, int(result), static_cast<unsigned long long>(missing),
                    props.maxExtent.width, props.maxExtent.height, props.maxExtent.depth,
                    props.maxMipLevels, props.maxArrayLayers);
    }
    return ok;
}

bool capabilities() {
    Gpu gpu;
    gpu.open();
    const auto &limits = gpu.properties.limits;
    std::printf("compute invocations %u, group X %u, storage images %u, samplers %u, sampled "
                "images %u, max texture %ux%u, push constants %u\n",
                limits.maxComputeWorkGroupInvocations, limits.maxComputeWorkGroupSize[0],
                limits.maxPerStageDescriptorStorageImages, limits.maxPerStageDescriptorSamplers,
                limits.maxPerStageDescriptorSampledImages, limits.maxImageDimension2D,
                limits.maxImageDimension2D, limits.maxPushConstantsSize);
    const auto device = gpu.physical;
    VkPhysicalDeviceFeatures available{};
    vkGetPhysicalDeviceFeatures(device, &available);
    const bool nativeBgra = available.shaderStorageImageReadWithoutFormat &&
                            available.shaderStorageImageWriteWithoutFormat &&
                            (flags(device, VK_FORMAT_B8G8R8A8_UNORM) & bgra) == bgra &&
                            (flags(device, VK_FORMAT_R8G8B8A8_UNORM) & bgra) == bgra;
    constexpr auto packed = VK_FORMAT_B4G4R4A4_UNORM_PACK16;
    constexpr auto survey =
        linear | VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_2_TRANSFER_DST_BIT;
    const bool packedSurvey = (flags(device, packed) & survey) == survey;
    std::printf("native BGRA candidate %s (surface independent), survey %s\n",
                nativeBgra ? "yes" : "no", packedSurvey ? "BGRA4444" : "RGBA8888");
    // Largest known workgroups are 128x1 and 16x16, wave and cloud reduction
    // use five storage images. Compare the sampled-image threshold with the
    // live descriptor peak printed by discipline-scene after renderer changes.
    constexpr unsigned landSamplers = 32;
    bool ok = limits.maxComputeWorkGroupInvocations >= 256 &&
              limits.maxComputeWorkGroupSize[0] >= 128 &&
              limits.maxPerStageDescriptorStorageImages >= 5 &&
              limits.maxPerStageDescriptorSamplers >= landSamplers &&
              limits.maxPerStageDescriptorSampledImages >= landSamplers &&
              limits.maxPushConstantsSize >= 128;
    constexpr VkExtent3D grid{gridSide, gridSide, 1}, screen{1920, 1080, 1};
    const Probe required[]{
        {"heights", VK_FORMAT_R16_UNORM, upload, linear, grid},
        {"lakes", VK_FORMAT_R8_UNORM, upload, linear, grid},
        {"survey", packedSurvey ? packed : VK_FORMAT_R8G8B8A8_UNORM, upload, linear, grid},
        {"climate", VK_FORMAT_R8G8B8A8_UNORM, compute, linear, grid},
        {"regions",
         VK_FORMAT_R8G8_UNORM,
         upload,
         linear,
         {regionalSide, regionalSide, 1},
         1,
         regionalCount},
        {"material", VK_FORMAT_R8G8B8A8_UNORM, upload, linear, {1024, 1024, 1}, 11},
        {"grass", VK_FORMAT_R8G8B8A8_UNORM, upload, linear, {512, 512, 1}, 10, 2},
        {"coast", VK_FORMAT_R8G8B8A8_UNORM, readable, linear, {1024, 1024, 1}},
        {"basin optics",
         VK_FORMAT_R16G16B16A16_SFLOAT,
         upload,
         linear,
         {water::OpticsTable::depths, water::OpticsTable::rows, 1}},
        {"sky tables", VK_FORMAT_R32G32B32A32_SFLOAT, upload, linear, {128, 128, 1}},
        {"shadow", VK_FORMAT_R32_SFLOAT, readable, linear, grid},
        {"waves", VK_FORMAT_R16G16B16A16_SFLOAT, readable, linear, {128, 128, 1}, 5, 4},
        {"cloud density",
         VK_FORMAT_R8G8B8A8_UNORM,
         readable,
         linear,
         {Clouds::width, Clouds::width, Clouds::slices}},
        {"cloud shade", VK_FORMAT_R8G8B8A8_UNORM, readable, linear, {768, 768, 1}, 6},
        {"mist", VK_FORMAT_R16G16B16A16_SFLOAT, compute, linear, {96, 54, 48}},
        {"depth", VK_FORMAT_D32_SFLOAT,
         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, 0, screen},
        {"HDR", VK_FORMAT_R16G16B16A16_SFLOAT, compute | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
         linear | VK_FORMAT_FEATURE_2_COLOR_ATTACHMENT_BLEND_BIT, screen},
        {"final", VK_FORMAT_R8G8B8A8_UNORM,
         VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
         linear | VK_FORMAT_FEATURE_2_BLIT_SRC_BIT, screen}};
    for (const auto &probe : required) {
        ok &= check(device, probe);
    }
    std::printf("single tile / 1080p %zu usage probes + shader limits %s\n", std::size(required),
                ok ? "passed" : "FAILED");
    return ok;
}
} // namespace

int main(int argc, char **argv) try {
    if (argc == 2 && std::string_view(argv[1]) == "--owners") {
        return owners() ? 0 : 2;
    }
    if (argc == 2 && std::string_view(argv[1]) == "--layout") {
        layout();
        return 0;
    }
    if (argc == 1) {
        return capabilities() ? 0 : 2;
    }
    throw std::invalid_argument("Expected --owners, --layout or no arguments");
} catch (const std::exception &error) {

    std::fprintf(stderr, "%s\n", error.what());
    return 1;
}
