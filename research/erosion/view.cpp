#include "views.hpp"
#include "png.hpp"
#include <cstdio>
#include <memory>
#include <string>

namespace {
using namespace fly;

// Offscreen laboratory only. Keep the two scenes' camera and history
// initialization identical. Only the terrain vertex pass changes.
void render(const Gpu& gpu,const Terrain& field,View v,const std::string& path,bool erosion) {
    Renderer renderer;
    renderer.create(gpu,field,v.extent);
    if(erosion){
        auto& r=renderer.relief;
        const auto size=r.pipeline.pushSize;
        std::destroy_at(&r.pipeline);
        std::construct_at(&r.pipeline);
        r.pipeline.graphics(gpu,"erosion-water.vert",nullptr,{},
                            {texture(r.heights,gpu.linear),
                             storage(r.instances,2*maxPatches*sizeof(Patch)),
                             texture(renderer.lakeMask,gpu.linear)},size);
    }
    Buffer copy;
    copy.create(gpu,4ull*v.extent.width*v.extent.height,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    for(bool mask:{false,true}){
        v.scene.surfaceMask=mask;
        auto cmd=gpu.begin();
        int n=renderer.record(cmd,0,field,v.scene);
        renderer.final.readback(cmd,copy);
        gpu.finish(cmd);
        auto file=path+(mask?"-mask.png":".png");
        savePng(file.c_str(),v.extent,copy);
        printf("%s · %d terrain patches · adapted from ©Kartverket (CC BY 4.0)\n",file.c_str(),n);
    }
}
} // namespace

int main(int argc,char** argv)try{
    if(argc!=3)throw std::runtime_error("erosion-view VIEW PATH_PREFIX");
    auto v=fly::reference(argv[1]);
    fly::Terrain field;
    field.load({&v.map,1},1);
    fly::Gpu gpu;
    gpu.open();
    render(gpu,field,v,std::string(argv[2])+"-base",false);
    render(gpu,field,v,std::string(argv[2])+"-model",true);
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
