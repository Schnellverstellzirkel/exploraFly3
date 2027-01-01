#pragma once
#include <span>
#include <vulkan/vulkan.h>

namespace fly {
void checkVk(VkResult result, const char *call);
#define VK_TRY(call) ::fly::checkVk((call), #call)

VkFormat surfaceFormat(VkPhysicalDevice physical, VkSurfaceKHR surface);

struct Gpu {
    VkInstance instance{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkDevice device{};
    uint32_t family{};
    uint32_t timerBits{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkSampler linear{}, repeat{}, nearest{}, repeatNearest{};
    uint32_t presentFamily{};
    VkQueue presentQueue{};
    bool surfaceMaintenance{}, presentFences{}, nativeBgra{}, multiIndirect{}, dualSource{};
    PFN_vkWaitForPresentKHR waitForPresent{};

    Gpu() = default;
    Gpu(const Gpu &) = delete;
    Gpu &operator=(const Gpu &) = delete;
    ~Gpu();
    void open();
    // Windowed setup creates the native surface between these calls.
    void createInstance(std::span<const char *const> extensions);
    void createDevice(VkSurfaceKHR surface);
    uint32_t memoryType(uint32_t valid, VkMemoryPropertyFlags needs,
                        VkMemoryPropertyFlags prefer = 0) const;
    VkCommandBuffer begin() const;
    void finish(VkCommandBuffer cmd) const;
};

struct Buffer {
    VkDevice device{};
    VkBuffer handle{};
    VkDeviceMemory memory{};
    VkDeviceSize size{};
    void *ptr{};

    Buffer() = default;
    Buffer(const Buffer &) = delete;
    Buffer &operator=(const Buffer &) = delete;
    ~Buffer();
    void create(const Gpu &gpu, VkDeviceSize bytes, VkBufferUsageFlags usage, bool host,
                VkMemoryPropertyFlags preferred = VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    // One immutable allocation for storage data and, optionally, indices.
    void upload(const Gpu &gpu, VkBufferUsageFlags usage, const void *src, VkDeviceSize first,
                const void *second = nullptr, VkDeviceSize count = 0);
};

struct Use {
    VkImageLayout layout;
    VkPipelineStageFlags2 stage;
    VkAccessFlags2 access;
};

constexpr Use colorWrite{VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                         VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                         VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT};
constexpr Use copyFrom{VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                       VK_ACCESS_2_TRANSFER_READ_BIT};

constexpr Use copyTo{VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                     VK_ACCESS_2_TRANSFER_WRITE_BIT};
constexpr Use sampled{VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                      VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                          VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                      VK_ACCESS_2_SHADER_SAMPLED_READ_BIT};
constexpr Use storeOnly{VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                        VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT};

struct Image {
    VkDevice device{};
    VkImage handle{};
    VkDeviceMemory memory{};
    VkImageView view{};
    VkFormat format{};
    VkExtent2D extent{};
    VkImageSubresourceRange range{};
    Use use{};

    Image() = default;
    Image(const Image &) = delete;
    Image &operator=(const Image &) = delete;
    ~Image();
    void create(const Gpu &gpu, VkExtent2D size, VkFormat fmt, VkImageUsageFlags usage,
                uint32_t levels = 1, uint32_t slices = 1, uint32_t layers = 1);
    // Arrays store all layers of one mip together, largest mip first.
    void upload(const Gpu &gpu, VkExtent2D size, VkFormat fmt, const void *bytes,
                VkDeviceSize count, uint32_t levels = 1, uint32_t layers = 1);
    void transition(VkCommandBuffer cmd, Use next);
    void readback(VkCommandBuffer cmd, Buffer &target, uint32_t level = 0);
};
} // namespace fly
