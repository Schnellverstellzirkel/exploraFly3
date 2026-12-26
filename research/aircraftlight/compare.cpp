#include "views.hpp"
#include "scene.hpp"
#include <random>
namespace fly {extern Aircraft *alternateAircraft;}
namespace {
#ifdef COCKPIT_SHADOW
const Pose shots[]={
    {"inside",{},0,-6.5,0,65,-34,55,0,true},
    {"gauges",{},0,-31,0,32,-34,55,0,true},
    {"dial",{},-6.5,-25,0,10,-34,55,0,true},
    {"zoom",{},-6.5,-25,0,4,-34,55,0,true},
    {"screws",{},-6.5,-25,0,10,-64,36,0,true},
    {"starboard",{},36,-35,0,42,-34,55,0,true},
    {"blade",{},0,-10,0,40,116,18,0,true},
    {"port",wyvern::portCamera,90,8,0,60.44,25,37,0,false},
};
const char *labels[]={"global","focus"};
#else
const auto &shots=studies;
const char *labels[]={"D32","D16"};
#endif
struct Distribution {
    std::vector<double> samples;
    void print(const char *label) {
        size_t n=samples.size();
        if(!n)throw std::runtime_error("No timestamps");
        std::sort(samples.begin(),samples.end());
        printf(" %s %.4f/%.4f",label,samples[(n-1)/2],samples[(n-1)*95/100]);
    }
};
struct Scores {
    Distribution map,draw,plane,land,total;
    void add(const Times &t) {
        double a=0,b=0,c=0;
        for(uint32_t i=0;i<t.count;++i) {
            std::string_view name=t.names[i];
            if(name=="hull shadow")a=t.ms[i];
            if(name=="Wyvern")b=t.ms[i];
            if(name=="land")c=t.ms[i];
        }
        if(!(a>0.&&b>0.&&c>0.))throw std::runtime_error("Expected complete frame timing");
        map.samples.push_back(a);
        draw.samples.push_back(b);
        plane.samples.push_back(a+b);
        land.samples.push_back(c);
        total.samples.push_back(t.total);
    }
    void print() {
        map.print("cast");draw.print("draw");plane.print("plane");land.print("land");total.print("frame");puts("");
    }
};
} // namespace
int main(int argc,char **argv)try{
    if(argc<2)throw std::runtime_error("aircraftlight-compare prefix [pairs [width [view...]]]");
    unsigned n=argc>2?std::max(1,std::atoi(argv[2])):41;
    uint32_t width=argc>3?std::atoi(argv[3]):1920;
    VkExtent2D size{width,width*9/16};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu,field,size);
    Aircraft other;
    alternateAircraft=&other;
    other.create(gpu,uniform(renderer.uniforms,sceneStride),renderer.sky.view,renderer.shadow.field,
                 renderer.clouds.shade,renderer.paint,renderer.panorama);
#ifdef COCKPIT_SHADOW
    if(renderer.aircraft.cockpitMap.extent.width!=1||other.cockpitMap.extent.width<=1)throw std::runtime_error("Invalid cockpit pair");
#else
    if(renderer.aircraft.map.format!=VK_FORMAT_D32_SFLOAT||other.map.format!=VK_FORMAT_D16_UNORM)throw std::runtime_error("Invalid map pair");
#endif
    auto alternate=texture(other.map,gpu.nearest);
    VkWriteDescriptorSet swap{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    swap.dstSet=renderer.shade.sets[1];
    swap.dstBinding=14;
    swap.descriptorCount=1;
    swap.descriptorType=alternate.type;
    swap.pImageInfo=&alternate.image;
    vkUpdateDescriptorSets(gpu.device,1,&swap,0,nullptr);
    Frames queue;
    queue.create(gpu,true);
    Buffer copy;
    copy.create(gpu,4ull*size.width*size.height,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    std::mt19937 rand(15441);
    printf("%u x %u, %u randomized paired frames · p50/p95 milliseconds\n",size.width,size.height,n);
    for(auto &pose:shots) {
        if(argc>4&&std::none_of(argv+4,argv+argc,[&](auto s){return std::string_view(s)==pose.tag;}))continue;
        Scene scene=setup(pose);
        scene.temporal=false;
#ifdef COCKPIT_SHADOW
        scene.weather.cover=0.;
#endif
        Scores scores[2];
        constexpr int warm=10;
        for(unsigned i=0;i<n+warm;i++){
            scene.time=i/240.;
            scene.aircraft.frontAngle=scene.time*scene.aircraft.rpm*pi/30.;
            scene.aircraft.rearAngle=wyvern::rearOffset-scene.aircraft.frontAngle;
            unsigned first=rand()&1u;
            for(unsigned id:{first,first^1u}) {
                auto &frame=queue.slots[id];
                auto cmd=frame.begin();
                renderer.record(cmd,id,field,scene,&frame);
                if(i==warm-1)renderer.final.readback(cmd,copy);
                frame.submit();
                frame.wait();
                if(i>=warm)scores[id].add(frame.report);
                if(i==warm-1) {
                    auto name=std::string(argv[1])+pose.tag+"-"+labels[id]+".png";
                    savePng(name.c_str(),size,copy);
                }
            }
        }
        for(unsigned id:{0u,1u}){
            printf("%s %s",pose.tag,labels[id]);
            scores[id].print();
        }
    }
    puts("Terrain adapted from © Kartverket (CC BY 4.0)");
}catch(const std::exception&e){
    fprintf(stderr,"%s\n",e.what());return 2;
}
