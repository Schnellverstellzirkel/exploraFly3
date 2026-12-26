#include "renderer.hpp"
#include "eyewear.hpp"
#include "flight.hpp"
#include "png.hpp"
#include <cstdio>
#include <cstdlib>
#include <chrono>
#include <stdexcept>
#include <string_view>
using namespace fly;

namespace {
Frame *active;
uint32_t firstCabin, cabinSize;
bool drawCabin;
}

// Bracket exactly the one real opaque interior dispatch. No shader edits,
// profiling branches or clock probes belong in production.
extern "C" VKAPI_ATTR void VKAPI_CALL __real_vkCmdDrawIndexed(VkCommandBuffer, uint32_t, uint32_t,
                                                             uint32_t, int32_t, uint32_t);
extern "C" VKAPI_ATTR void VKAPI_CALL __wrap_vkCmdDrawIndexed(VkCommandBuffer cmd,uint32_t count,
                uint32_t instances,uint32_t start,int32_t offset,uint32_t instance) {
    if(active && cmd==active->cmd && count==cabinSize && start==firstCabin && active->report.count && std::string_view(active->report.names[active->report.count-1])=="land") {
        active->mark("pre");
        if(drawCabin)__real_vkCmdDrawIndexed(cmd,count,instances,start,offset,instance);
        active->mark("panel");
    } else {
        __real_vkCmdDrawIndexed(cmd,count,instances,start,offset,instance);
    }
}

namespace {
struct Meter {
    std::vector<double> samples;
    void print(const char *label) {
        std::sort(samples.begin(),samples.end());
        auto q=[&](size_t centile){return samples.at((samples.size()-1)*centile/100);};
        printf(",%s,%zu,%.3f,%.3f,%.3f",label,samples.size(),q(50),q(95),q(99));
    }
};
struct Report {
    Meter pre, panel, after, sum, total, record;
    void add(const Times &t) {
        double combined=0;
        for(uint32_t i=0;i<t.count;++i) {
            auto name=std::string_view(t.names[i]);
            double us=1000*t.ms[i];
            if(name=="pre")pre.samples.push_back(us);
            else if(name=="panel")panel.samples.push_back(us);
            else if(name=="Wyvern")after.samples.push_back(us);
            else continue;
            combined+=us;
        }
        sum.samples.push_back(combined);
        total.samples.push_back(1000*t.total);
    }
    void print(const char *view,bool enabled) {
        printf("%s,%s",view,enabled?"visible":"omitted");
        pre.print("hull"); panel.print("cabin"); after.print("glass"); sum.print("aircraft");
        total.print("total"); record.print("cpu");
        printf("\n");
    }
};

struct CameraView {
    std::string_view name;
    VkExtent2D extent;
    V3 origin;
    double heading,elevation,fov;
    bool inside=true;
};
constexpr CameraView views[]{
    {"glasses",{1280,720},wyvern::eye+eyewear::corner,0,-6.5,41.56},
    {"instruments",{1280,720},wyvern::eye+eyewear::corner,6,-31,36},
    {"tub",{1280,720},wyvern::eye+eyewear::corner,3,-49,48},
    {"forward",{1920,1080},wyvern::eye,0,-6.5,65},
    {"gauges",{1920,1080},wyvern::eye,0,-31,32},
    {"port",{1440,1080},wyvern::eye,-36,-35,42},
    {"starboard",{1440,1080},wyvern::eye,36,-35,42},
    {"dial",{1024,1024},wyvern::eye,-6.5,-25,10},
    {"altimeter",{1024,1024},wyvern::eye,-7.8,-33,9},
    {"engine",{1024,1024},wyvern::eye,17,-29,16},
    {"foldback",{1280,720},wyvern::eye,-95,-32,58},
    {"manual",{980,836},{0,-.669,1.455},0,-20.4,36},
    {"fin",{1920,1080},wyvern::finCamera,0,-12,60.44,false},
    {"chase",{1920,1080},{-7.5,-15.1,3.8},26,-10,45,false},
};
void measureView(const Gpu &gpu,Renderer &renderer,const Terrain &field,Scene scene,int frames,
                 const char *name) {
    Frames queue;
    queue.create(gpu,true);
    firstCabin=renderer.aircraft.pilotEnd;
    cabinSize=renderer.aircraft.opaqueEnd-firstCabin;
    printf("Cabin %u indices at %u, frame units microseconds, n/median/p95/p99\n",cabinSize,firstCabin);
    Report records[2];
    constexpr int warm=40;
    for(int i=0;i<warm+2*frames+int(framesInFlight);++i) {
        auto &slot=queue.slots[i%framesInFlight];
        slot.wait();
        int received=i-int(framesInFlight);
        auto state=[](int j){return (j&1)^((j>>1)&1);};
        if(received>=warm)records[state(received)].add(slot.report);
        if(i>=warm+2*frames)continue;
        scene.time=i/240.;
        double angle=std::fmod(scene.time*scene.aircraft.rpm*pi/30.,2*pi);
        scene.aircraft.frontAngle=angle;
        scene.aircraft.rearAngle=wyvern::rearOffset-angle;
        auto cmd=slot.begin();
        active=&slot;
        drawCabin=state(i);
        auto start=std::chrono::steady_clock::now();
        renderer.record(cmd,slot.index,field,scene,&slot);
        auto end=std::chrono::steady_clock::now();
        active=nullptr;
        if(i>=warm)
            records[state(i)].record.samples.push_back(std::chrono::duration<double,std::micro>(end-start).count());
        slot.submit();
    }
    queue.drain();
    records[0].print(name,false);
    records[1].print(name,true);
}
}

int main(int argc,char **argv) try {
    if(argc<3)throw std::runtime_error("Usage cockpit-profile FILE VIEW [pairs [bank sunBearing sunPitch climb speed altitude autoFrames clearance]]");
    auto value=[&](int i,double fallback){ return argc>i? std::atof(argv[i]):fallback; };
    auto view=std::find_if(std::begin(views),std::end(views),[&](auto &v){return v.name==argv[2];});
    if(view==std::end(views))throw std::runtime_error("Unknown view");
    int pairs=int(value(3,0));
    if(pairs<0 || pairs>1000)throw std::runtime_error("Pair count must be 0..1000");
    auto frame=launch({-4400,9230,value(9,2000)},rad(116),rad(value(7,-3)),rad(value(4,26)),value(8,137));
    Scene scene;
    scene.aircraft=airView(frame,view->inside);
    scene.light.sun=orientation(rad(value(5,25)),rad(value(6,37))).forward;
    scene.camera.eye=frame.location+frame.pose*view->origin;
    scene.camera.axes=(frame.pose*attitude(rad(view->heading),rad(view->elevation))).axes();
    scene.camera.nearPlane=.035;
    scene.camera.verticalFov=rad(view->fov);
    if(view->name=="glasses"||view->name=="instruments"||view->name=="tub") {
        scene.camera=eyewear::view(scene.aircraft,view->name=="glasses"?eyewear::field(16./9.):rad(view->fov),
                                   rad(view->heading),rad(view->elevation+6.5));
    }
    if(argc>11)scene.aircraft.clearance=value(11,-1.);
    scene.density=195;
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu,field,view->extent);
    Buffer copy;
    copy.create(gpu,4ull*view->extent.width*view->extent.height,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    int autoFrames=std::clamp(int(value(10,0)),0,1800);
    if(autoFrames) {
        scene.sensor.automatic=true;
        // Let the same light meter and temporal history as the live view
        // settle at a fixed camera pose. No alternation during warmup.
        for(int i=0;i<autoFrames;++i) {
            scene.time=i/60.;
            auto warm=gpu.begin();
            renderer.record(warm,i%framesInFlight,field,scene);
            gpu.finish(warm);
        }
        scene.time=autoFrames/60.;
    }
    auto cmd=gpu.begin();
    renderer.record(cmd,autoFrames%framesInFlight,field,scene);
    renderer.final.readback(cmd,copy);
    gpu.finish(cmd);
    savePng(argv[1],view->extent,copy);
    auto source=renderer.sky.frame(scene.camera,double(view->extent.width)/view->extent.height,scene.light);
    constexpr V3 photopic{.2126,.7152,.0722};
    double lux=dot(source.ambient.xyz()*pi+source.direct.xyz()*std::max(0.f,source.sun.z),photopic)*
               (133100./dot(photopic,{1,.982,.965}));
    printf("Incident %.6f lux at sun elevation %.2f\n",lux,value(6,37));
    auto exp=renderer.optics.exposure;
    printf("Exposure gain %.4f, shutter %.3f ms, ISO %.2f\n",exp.gain,exp.shutter*1000.,exp.iso);
    printf("%s, terrain derived from Kartverket CC BY 4.0\n",argv[1]);
    if(pairs)measureView(gpu,renderer,field,scene,pairs,argv[2]);
} catch(const std::exception &e) {
    std::fprintf(stderr,"%s\n",e.what());
    return 1;
}
