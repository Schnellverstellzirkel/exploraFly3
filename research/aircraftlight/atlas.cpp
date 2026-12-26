#include "aircraftlight_cache.hpp"
#include "frames.hpp"
#include "scene.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <random>
#include <stdexcept>
using namespace fly;
namespace {
constexpr VkFormat f32=VK_FORMAT_D32_SFLOAT,f16=VK_FORMAT_D16_UNORM;
enum Mode { regular,cast,compact };
const char *name(Mode mode) {return mode==regular?"wyvern.vert":mode==cast?"atlas.vert":"atlas-compact.vert";}
struct Chart {
    uint32_t size;
    VkFormat format;
    Mode mode;
    Image map;
    Pass pass;
    VkDeviceSize allocation{};
    std::vector<double> times;
    Chart(uint32_t side,VkFormat depth,Mode kind=regular):size(side),format(depth),mode(kind){}
    void create(const Gpu &gpu,Binding scene,const Buffer &full,const Buffer &points) {
        map.create(gpu,{size,size},format,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|
                   VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(gpu.device,map.handle,&req);
        allocation=req.size;
        pass.graphics(gpu,name(mode),nullptr,{.depth=format,.cull=VK_CULL_MODE_NONE},
                      {scene,storage(mode==compact?points:full)},128);
    }
    void render(Frame &frame,const Buffer &indices,uint32_t count,const std::array<F4,8> &state) {
        auto cmd=frame.cmd;
        beginDrawing(cmd,nullptr,&map,true);
        vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
        pass.bind(cmd,frame.index,state.data());
        vkCmdDrawIndexed(cmd,count,1,0,0,0);
        vkCmdEndRendering(cmd);
        map.transition(cmd,sampled);
        frame.mark("depth");
    }
    void print() {
        auto n=times.size();
        std::sort(times.begin(),times.end());
        printf("%4u D%u %-18s %6.2f MiB GPU p50 %.4f p95 %.4f max %.4f ms\n",size,
               format==f16?16:32,name(mode),allocation/1048576.,times[(n-1)/2],times[(n-1)*95/100],times.back());
    }
};
auto update(Buffer &scene,size_t i) {
    double theta=i*2.39996323;
    V3 sun=orientation(theta,.16+.9*(i%13)/12.).forward;
    V3 r=unit(cross(zenith,sun),east);
    V3 centre{.216,1.672,-1.571};
    constexpr double inv=1./15.75;
    Uniforms u{};
    u.wingCentre=pack(centre,1.);
    u.sky.sun=pack(sun);
    u.lightX=pack(r*inv,inv);
    u.lightY=pack(cross(sun,r)*inv);
    std::memcpy(scene.ptr,&u,sizeof u);
    auto a=orientation(theta*.157,.12*std::sin(theta),.74*std::cos(theta));
    return std::array<F4,8>{pack(centre,-1.52),pack(a.right),pack(a.forward),pack(a.up),
       F4{.3f,-.2f,.15f,float((i%5)*.25)},F4{float(theta),float(.7-theta),800.f,.65f},F4{},F4{0.,0.,0.,1.}};
}
void compare(const Gpu &gpu,Chart &base,Chart &candidate) {
    if(base.size!=candidate.size||base.format!=f32) throw std::runtime_error("Mismatched charts");
    size_t n=size_t(base.size)*base.size;
    Buffer a,b;
    a.create(gpu,n*4u,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    b.create(gpu,n*4u,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    auto cmd=gpu.begin();
    base.map.readback(cmd,a);
    candidate.map.readback(cmd,b);
    gpu.finish(cmd);
    size_t covered=0,miss=0,different=0;
    double sum=0.,maximum=0.;
    for(size_t i=0;i<n;++i) {
        double x=static_cast<float*>(a.ptr)[i];
        double y=candidate.format==f16?static_cast<uint16_t*>(b.ptr)[i]/65535.:static_cast<float*>(b.ptr)[i];
        if(!x&&!y)continue;
        covered++;
        if(!x||!y)miss++;
        if(x!=y)different++;
        double error=std::abs(y-x)*15750.;
        sum+=error*error;
        maximum=std::max(maximum,error);
    }
    printf("%4u %s D%u · %zu covered, %zu missing, %zu changed, RMS %.6f mm max %.6f mm\n",
           base.size,name(candidate.mode),candidate.format==f16?16:32,covered,miss,different,
           std::sqrt(sum/covered),maximum);
}
} // namespace
int main(int argc,char **argv)try{
    size_t samples=argc>1?std::max(1,std::atoi(argv[1])):81;
    Gpu gpu;
    gpu.open();
    auto mesh=wyvern::build();
    bool loaded=wyvern::lighting::read(mesh,"assets/aircraftlight.efa");
    std::vector<F4> positions;
    for(auto &v:mesh.vertices) positions.push_back(pack(v.point.xyz(),v.param.z));
    Buffer scene,full,points,indices;
    scene.create(gpu,sceneStride*framesInFlight,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,true);
    full.upload(gpu,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,mesh.vertices.data(),mesh.vertices.size()*sizeof(wyvern::Vertex));
    points.upload(gpu,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,positions.data(),positions.size()*sizeof(F4));
    indices.upload(gpu,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,mesh.indices.data(),mesh.inside*sizeof(uint32_t));
    Chart charts[]={{1024,f32},{1024,f16},{1024,f32,cast},{1024,f32,compact},
                    {1536,f32},{1536,f16},{1536,f16,cast},{1536,f16,compact},
                    {2048,f32},{2048,f16},{2048,f16,cast},{2048,f16,compact},
                    {1440,f16},{1440,f16,cast},{1440,f16,compact}};
    constexpr size_t count=std::size(charts);
    static_assert(count<=maxMarks);
    for(auto &c:charts)c.create(gpu,uniform(scene,sceneStride),full,points);
    std::array<size_t,count> order;
    std::iota(order.begin(),order.end(),0);
    std::mt19937 rng(174358996);
    Frame frame;
    frame.create(gpu,0);
    printf("%zu vertices, %u triangles, %zu randomized repetitions, cache %d, stream %.2f MiB\n",
           mesh.vertices.size(),mesh.inside/3,samples,loaded,points.size/1048576.);
    for(size_t i=0;i<samples+24;++i){
        std::shuffle(order.begin(),order.end(),rng);
        auto state=update(scene,i);
        frame.begin();
        for(size_t id:order)charts[id].render(frame,indices,mesh.inside,state);
        frame.submit();
        frame.wait();
        if(i>=24)for(size_t j=0;j<count;j++)charts[order[j]].times.push_back(frame.report.ms[j]);
    }
    for(auto &c:charts)c.print();
    for(auto i:{0,4,8})for(auto j:{1,2,3})compare(gpu,charts[i],charts[i+j]);
}catch(const std::exception &e){
    fprintf(stderr,"%s\n",e.what());return 2;
}
