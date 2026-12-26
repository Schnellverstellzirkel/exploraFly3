#pragma once
#include "gpu.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace resident_lab {
// Diagnostic only. Serialise a newly built pipeline in memory, recreate
// it immediately through a second cache, then compare a normal repeat.
// The same process and driver can retain independent internal caches.
struct CacheProbe {
    using Clock = std::chrono::steady_clock;
    const bool enabled = std::getenv("FLY_RESIDENT_CACHE") != nullptr;
    size_t bytes{}, pipelines{}, hits{};
    double serialized{}, automatic{}, roundtrip{};

    struct Cache {
        VkDevice device;
        VkPipelineCache object{};

        Cache(VkDevice d, const std::vector<uint8_t> &data = {}) : device(d) {
            VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
            ci.initialDataSize = data.size();
            ci.pInitialData = data.data();
            VK_TRY(vkCreatePipelineCache(device, &ci, nullptr, &object));
        }

        Cache(const Cache &) = delete;

        ~Cache() { vkDestroyPipelineCache(device, object, nullptr); }
    };

    template <class Real, class Info>
    VkResult run(Real real, VkDevice device, VkPipelineCache existing, uint32_t count,
                 const Info *spec, const VkAllocationCallbacks *a, VkPipeline *out) {
        if (!enabled || existing || count != 1 || a) {
            return real(device, existing, count, spec, a, out);
        }
        Cache initial(device);
        auto result = real(device, initial.object, count, spec, a, out);
        if (result != VK_SUCCESS) {
            return result;
        }
        auto now = []() { return Clock::now(); };
        auto elapsed = [&](auto begin) {
            return std::chrono::duration<double, std::milli>(now() - begin).count();
        };
        auto begin = now();
        size_t n = 0;
        VK_TRY(vkGetPipelineCacheData(device, initial.object, &n, nullptr));
        std::vector<uint8_t> data(n);
        VK_TRY(vkGetPipelineCacheData(device, initial.object, &n, data.data()));
        data.resize(n);
        bytes += n;
        Cache restored(device, data);
        roundtrip += elapsed(begin);
        auto trial = [&](VkPipelineCache cache) {
            VkPipelineCreationFeedback feedback{};
            VkPipelineCreationFeedbackCreateInfo report{
                VK_STRUCTURE_TYPE_PIPELINE_CREATION_FEEDBACK_CREATE_INFO};
            report.pNext = spec->pNext;
            report.pPipelineCreationFeedback = &feedback;
            Info info = *spec;
            info.pNext = &report;
            VkPipeline tmp{};
            auto start = now();
            VK_TRY(real(device, cache, 1, &info, nullptr, &tmp));
            auto time = elapsed(start);
            vkDestroyPipeline(device, tmp, nullptr);
            if (cache) {
                serialized += time;
                hits += (feedback.flags &
                         VK_PIPELINE_CREATION_FEEDBACK_APPLICATION_PIPELINE_CACHE_HIT_BIT) != 0;
            } else {
                automatic += time;
            }
        };
        if (pipelines++ % 2) {
            trial(restored.object);
            trial(VK_NULL_HANDLE);
        } else {
            trial(VK_NULL_HANDLE);
            trial(restored.object);
        }
        return result;
    }

    void report() const {
        if (enabled) {
            std::printf("cache,pipelines=%zu,bytes=%zu,hits=%zu,serialize-ms=%.3f,replay-ms=%.3f,"
                        "automatic-ms=%.3f\n",
                        pipelines, bytes, hits, roundtrip, serialized, automatic);
        }
    }
};
} // namespace resident_lab
