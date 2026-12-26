// Matched, fixed-exposure renderer experiment. No modifications to images.
// The old branches reproduce one error in isolation on the current engine.
#include "alternate.hpp"
#include "views.hpp"
#include "png.hpp"
#include <cstdio>
#include <string>
using namespace fly;

int main(int argc, char **argv)try{
    if(argc!=3)throw std::runtime_error("skyab olden|vatn output-prefix");
    auto v=reference(argv[1]);
    v.scene.temporal=false;
    v.scene.sensor={};
    Terrain field;
    field.load({&v.map,1},1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu,field,v.extent);
    skycheck::Alternate camera(renderer.reflection,"eye.comp.spv");
    auto flux=renderer.sky.irradiance;
    auto old=renderer.sky.scatter;
    Buffer copy;
    copy.create(gpu,4ull*v.extent.width*v.extent.height,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    auto render=[&](const char *name,bool mask){
        v.scene.surfaceMask=mask;
        auto cmd=gpu.begin();
        renderer.record(cmd,0,field,v.scene);
        renderer.final.readback(cmd,copy);
        gpu.finish(cmd);
        auto path=std::string(argv[2])+"-"+name+".png";
        savePng(path.c_str(),v.extent,copy);
        std::printf("%s · %ux%u · adapted from ©Kartverket (CC BY 4.0)\n",
                    path.c_str(),v.extent.width,v.extent.height);
    };
    render("physical",false);
    render("mask",true);
    renderer.sky.irradiance.table=old;
    render("ambient",false);
    // Compare using the eye's own map AND corresponding planet limb.
    std::swap(renderer.reflection.pipeline,camera.pipeline);
    auto source=texture(renderer.sky.view,gpu.linear);
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet=renderer.reflection.sets[0];
    w.dstBinding=2;
    w.descriptorCount=1;
    w.descriptorType=source.type;
    w.pImageInfo=&source.image;
    vkUpdateDescriptorSets(gpu.device,1,&w,0,nullptr);
    render("both",false);
    renderer.sky.irradiance=flux;
    render("eye",false);
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
