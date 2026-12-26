#pragma once
#include "pass.hpp"
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

// Laboratory only. Keep the renderer's descriptor layout and change only
// the hypothesis under test. Swap these handles before recording a batch.
namespace skycheck {
struct Alternate {
    VkDevice device;
    VkPipeline pipeline{};
    Alternate(const fly::Pass &pass,const char *name):device(pass.device){
        auto path=std::filesystem::read_symlink("/proc/self/exe").parent_path()/"research"/"skycheck"/name;
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        auto n=in.tellg();
        if(n<20 || n%4)throw std::runtime_error("Missing or invalid alternative shader "+path.string());
        std::vector<uint32_t> code(size_t(n)/4);
        in.seekg(0);
        if(!in.read(reinterpret_cast<char*>(code.data()),n))throw std::runtime_error("Truncated shader");
        VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        module.codeSize=size_t(n);
        module.pCode=code.data();
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.layout=pass.layout;
        pc.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        pc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
        pc.stage.pName="main";
        VK_TRY(vkCreateShaderModule(device,&module,nullptr,&pc.stage.module));
        auto status=vkCreateComputePipelines(device,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline);
        vkDestroyShaderModule(device,pc.stage.module,nullptr);
        VK_TRY(status);
    }
    Alternate(const Alternate&)=delete;
    Alternate& operator=(const Alternate&)=delete;
    ~Alternate(){vkDestroyPipeline(device,pipeline,nullptr);}
};
}
