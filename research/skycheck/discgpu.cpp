#include "camera.hpp"
#include "frames.hpp"
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string_view>
#include <vector>

using namespace fly;
namespace {
void energies(const Gpu &gpu) {
    constexpr int n=243;
    Buffer results;
    results.create(gpu,n*sizeof(F4),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
    Pass probe;
    probe.compute(gpu,"discprobe.comp",{storage(results)},sizeof(float));
    std::puts("Height FOV    signed bias %, RMS %, peak % over 243 offsets\n"
              "             legacy                    normalized                geometric                 fp16 geometric");
    for(double fov:{60.,95.}) {
        for(int height:{180,360,540,720,1080,1440,2160}) {
            float width=float(std::tan(.5*rad(fov))/height);
            auto cmd=gpu.begin();
            probe.bind(cmd,0,&width);
            vkCmdDispatch(cmd,n,1,1);
            VkMemoryBarrier2 bar{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            bar.srcStageMask=VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            bar.srcAccessMask=VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
            bar.dstStageMask=VK_PIPELINE_STAGE_2_HOST_BIT;
            bar.dstAccessMask=VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo dep{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            dep.memoryBarrierCount=1;
            dep.pMemoryBarriers=&bar;
            vkCmdPipelineBarrier2(cmd,&dep);
            gpu.finish(cmd);
            std::printf("%4d %2.0f",height,fov);
            auto v=static_cast<float*>(results.ptr);
            for (int k=0;k<4;k++){
                double bias=0,rms=0,peak=0;
                for(int i=0;i<n;++i){
                    double x=100.*(v[4*i+k]-1.);
                    if(!std::isfinite(x))throw std::runtime_error("Invalid solar energy");
                    bias+=x;
                    rms+=x*x;
                    peak=std::max(peak,std::abs(x));
                }
                std::printf("  %+8.4f %8.4f %8.4f",bias/n,std::sqrt(rms/n),peak);
                if(k==2 && peak>.05)throw std::runtime_error("Disc integration drift");
            }
            std::puts("");
        }
    }
}

struct CameraSun { Lens lens; F4 sun; };
void timing(const Gpu &gpu, int frames){
    if(!frames)return;
    Image hdr;
    constexpr VkExtent2D extent{1920,1080};
    hdr.create(gpu,extent,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_STORAGE_BIT|VK_IMAGE_USAGE_SAMPLED_BIT);
    Pass shaders[3];
    constexpr const char *names[]{"disc0.comp","disc1.comp","disc2.comp"};
    for(int k=0;k<3;++k)shaders[k].compute(gpu,names[k],{output(hdr)},sizeof(CameraSun));
    Frames queue;
    queue.create(gpu);
    std::vector<Times> readings(frames);
    constexpr int warm=120;
    for(int i=-warm;i<frames;++i) {
        auto &slot=queue.slots[(i+warm)%framesInFlight];
        slot.wait();
        if(i>=int(framesInFlight))readings[i-framesInFlight]=slot.report;
        auto cmd=slot.begin();
        Camera camera{{0,0,500},orientation(rad(43.*std::sin(.03*i)),rad(20.)),rad(60.)};
        CameraSun frame{camera.lens(16./9.),pack(orientation(0.,rad(25.)).forward,-.012)};
        for(int j=0;j<3;j++){
            int k=(i+warm+j)%3;
            hdr.transition(cmd,storeOnly);
            shaders[k].bind(cmd,0,&frame);
            vkCmdDispatch(cmd,extent.width/8,extent.height/8,1);
            hdr.transition(cmd,sampled);
            slot.mark(names[k]);
        }
        slot.submit();
    }
    queue.drain();
    for (int i=std::max(0,frames-int(framesInFlight));i<frames;++i)
        readings[i]=queue.slots[(i+warm)%framesInFlight].report;
    for(std::string_view name:names){
        std::vector<double> t;
        for(auto &reading:readings){
            for(unsigned k=0;k<reading.count;++k)if(name==reading.names[k])t.push_back(reading.ms[k]*1000);
        }
        if(t.size()!=size_t(frames))throw std::runtime_error("Missing solar GPU timer");
        std::sort(t.begin(),t.end());
        auto q=[&](double f){return t[size_t((frames-1)*f)];};
        std::printf("%s p50 %7.3f p95 %7.3f p99 %7.3f μs after %d warm, %d timed\n",
                    name.data(),q(.50),q(.95),q(.99),warm,frames);
    }
}
} // namespace
int main(int argc,char **argv)try{
    int frames=argc>1 ? std::atoi(argv[1]):480;
    if(frames<0||frames>10000)throw std::runtime_error("Expected 0..10000 frames");
    Gpu gpu;
    gpu.open();
    energies(gpu);
    timing(gpu,frames);
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
