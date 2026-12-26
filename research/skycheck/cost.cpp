// Alternate the previous solar filter and the projected disc on the real
// renderer. Record matched pairs in ABBA order to reduce clock state bias.
#include "alternate.hpp"
#include "views.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace fly;
namespace {
void summarize(const char *name,std::vector<double> data){
    if(data.empty())throw std::runtime_error("No GPU samples");
    std::sort(data.begin(),data.end());
    auto q=[&](double p){return data[size_t(p*(data.size()-1))];};
    std::printf("%-10s %7.2f %7.2f %7.2f %7.2f µs\n",name,q(.05),q(.5),q(.95),q(.99));
}
void profile(Renderer &renderer,const Terrain &field,Scene scene,Frames &frames,
             skycheck::Alternate &old,double elevation,int n){
    constexpr int warm=64;
    std::vector<double> time[2];
    for(auto &t:time)t.resize(n);
    auto legacy=[](int i){return (i&1)==((i/2)&1);};
    auto collect=[&](int i,const Times &t){
        for(uint32_t k=0;k<t.count;++k){
            if(std::string_view(t.names[k])=="land"){
                time[legacy(i)][i/2]=t.ms[k]*1000;
                return;
            }
        }
        throw std::runtime_error("No land GPU timestamp");
    };
    constexpr int count=framesInFlight;
    for(int i=-warm;i<2*n;++i){
        auto &slot=frames.slots[(i+warm)%count];
        slot.wait();
        if(i>=count)collect(i-count,slot.report);
        double t=double(i/2)/n;
        scene.camera.axes=orientation(rad(193+60*std::sin(2*pi*t)),rad(elevation),
                                      rad(8*std::cos(2*pi*t)));
        scene.time=4*t;
        if(legacy(i))std::swap(renderer.shade.pipeline,old.pipeline);
        renderer.record(slot.begin(),slot.index,field,scene,&slot);
        slot.submit();
        if(legacy(i))std::swap(renderer.shade.pipeline,old.pipeline);
    }
    frames.drain();
    for(int i=2*n-count;i<2*n;++i)collect(i,frames.slots[(i+warm)%count].report);
    std::vector<double> delta(n);
    for(int i=0;i<n;++i)delta[i]=time[0][i]-time[1][i];
    std::printf("Pitch %+5.1f° · %d pairs · %d warm frames · p05 p50 p95 p99\n",elevation,n,warm);
    summarize("previous",time[1]);
    summarize("production",time[0]);
    summarize("paired Δ",delta);
}
}
int main(int argc,char **argv)try{
    int n=argc>1?std::atoi(argv[1]):200;
    if(n<4||n>2000)throw std::runtime_error("Expected 4 to 2000 pairs");
    auto v=reference("olden");
    v.scene.temporal=false;
    v.scene.density=168;
    Terrain field;
    field.load({&v.map,1},1);
    Gpu gpu;
    gpu.open();
    Renderer renderer;
    renderer.create(gpu,field,{1920,1080});
    skycheck::Alternate old(renderer.shade,"oldland.comp.spv");
    Frames frames;
    frames.create(gpu);
    for(double elevation:{-12.,25.,50.})
        profile(renderer,field,v.scene,frames,old,elevation,n);
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
