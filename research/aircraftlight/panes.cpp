#include "pane_reference.hpp"
#include "aircraftlight_glass.hpp"
#include "scene.hpp"
#include <cstring>
namespace {
void measure(const Gpu &gpu,uint32_t dim,const Model &mesh,const CpuTree &tree,const Canopy &canopy,const std::vector<Receiver> &probes) {
    Buffer scene,vertices,indices,sites;
    scene.create(gpu,sceneStride*framesInFlight,VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,true);
    vertices.upload(gpu,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,mesh.vertices.data(),mesh.vertices.size()*sizeof(Vertex));
    indices.upload(gpu,VK_BUFFER_USAGE_INDEX_BUFFER_BIT,mesh.indices.data(),mesh.indices.size()*sizeof(uint32_t));
    sites.create(gpu,probes.size()*sizeof(F4),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    auto readings=static_cast<F4*>(sites.ptr);
    auto uniformBinding=uniform(scene,sceneStride);
    PaneShadow chart;
    chart.create(gpu,uniformBinding,storage(vertices),mesh,dim);
    VkMemoryRequirements req1{},req2{};
    vkGetImageMemoryRequirements(gpu.device,chart.transfer.handle,&req1);
    vkGetImageMemoryRequirements(gpu.device,chart.depth.handle,&req2);
    Pass check;
    check.compute(gpu,"panes.comp",{uniformBinding,texture(chart.transfer,gpu.linear),storage(sites)},128);
    Frame frame;
    frame.create(gpu,0);
    Metric omitted,transfer;
    std::vector<double> times;
    constexpr int repetitions=12;
    for(int i=0;i<24;i++) {
        double angle=2.39996323*i+.23,z=(i+.5)/24.,radius=std::sqrt(1.-z*z);
        V3 sun{radius*std::cos(angle),radius*std::sin(angle),z};
        auto body=orientation(angle*.495,.417*std::sin(angle),.74*std::cos(angle));
        V3 worldSun=body.world(sun);
        V3 centre{.216,1.672,-1.571};
        constexpr double inv=1./15.75;
        V3 r=unit(cross(zenith,worldSun),east);
        Uniforms u{};
        u.wingCentre=pack(centre,1.);
        u.sky.sun=pack(worldSun);
        u.lightX=pack(r*inv,inv);
        u.lightY=pack(cross(worldSun,r)*inv);
        std::memcpy(scene.ptr,&u,sizeof u);
        std::array<F4,8> state{pack(centre),pack(body.right),pack(body.forward),pack(body.up)};
        for(size_t j=0;j<probes.size();j++)readings[j]=pack(centre+body.world(probes[j].p),-1.);
        auto cmd=frame.begin();
        vkCmdBindIndexBuffer(cmd,indices.handle,0,VK_INDEX_TYPE_UINT32);
        for(int pass=0;pass<repetitions;pass++) {
            chart.record(cmd,0,state.data());
            frame.mark("transfer");
        }
        check.bind(cmd,0,state.data());
        vkCmdDispatch(cmd,uint32_t(probes.size()+63)/64,1,1);
        VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        b.srcStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        b.srcAccessMask=VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        b.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT;
        b.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        d.memoryBarrierCount=1;
        d.pMemoryBarriers=&b;
        vkCmdPipelineBarrier2(cmd,&d);
        frame.submit();
        frame.wait();
        for(int sample=1;sample<repetitions;sample++)times.push_back(frame.report.ms[sample]);
        for(size_t j=0;j<probes.size();j++){
            auto &site=probes[j];
            if(!(readings[j].w>=0.f&&readings[j].w<=1.f))throw std::runtime_error("Invalid pane reading");
            double mu=dot(site.normal,sun);
            if(mu<=0.||dot(site.facet,sun)<=0.||tree.hit({site.p,sun,{1./sun.x,1./sun.y,1./sun.z}}))continue;
            double truth=canopy.trace(site.p,sun).flux;
            omitted.add(mu*(1.-truth));
            transfer.add(mu*(readings[j].w-truth));
        }
    }
    std::sort(times.begin(),times.end());
    printf("%u x %u, %zu cases, unit-transmission RMS %.5f, GPU RMS %.5f bias %+.5f. Memory %zu + %zu B, GPU p50 %.4f, p95 %.4f, max %.4f ms\n",dim,dim,transfer.n,omitted.rmse(),transfer.rmse(),transfer.bias(),size_t(req1.size),size_t(req2.size),times[(times.size()-1)/2],times[(times.size()-1)*95/100],times.back());
    if(transfer.rmse()>.6*omitted.rmse())throw std::runtime_error("Unexpected optical transfer error");
}
} // namespace
int main(int argc,char **argv)try{
    auto mesh=build();
    CpuTree bvh(mesh);
    Canopy canopy(mesh);
    auto probes=receivers(mesh,bvh,canopy,argc>1?std::atoi(argv[1]):640,64);
    Gpu gpu;
    gpu.open();
    for(unsigned side:{64,96,128})measure(gpu,side,mesh,bvh,canopy,probes);
}catch(const std::exception&e){
    fprintf(stderr,"%s\n",e.what());return 2;
}
