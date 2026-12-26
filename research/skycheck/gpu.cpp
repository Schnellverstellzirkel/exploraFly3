#include "sky.hpp"
#include "trial.hpp"
#include "frames.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <chrono>
#include <stdexcept>
using namespace fly;
using namespace skycheck;

namespace {
struct TestSky {
    struct Parameters { float height, sun, limb; int steps; };
    Image view;
    Pass builder;
    void create(const Gpu &gpu, const Sky &sky, VkExtent2D dims) {
        view.create(gpu,dims,VK_FORMAT_R16G16B16A16_SFLOAT,
                    VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        builder.compute(gpu,"legacy.comp",
                        {texture(sky.direct,gpu.linear),texture(sky.indirect,gpu.linear),output(view)},
                        sizeof(Parameters));
    }
    void draw(VkCommandBuffer cmd, const SkyFrame &state, int steps) {
        Parameters params{state.sun.w,state.sun.z,state.direct.w,steps};
        view.transition(cmd,storeOnly);
        builder.bind(cmd,0,&params);
        vkCmdDispatch(cmd,(view.extent.width+7)/8,(view.extent.height+7)/8,1);
        view.transition(cmd,sampled);
    }
};
struct Query {
    F4 sun;
    float waterLimb, limb;
    uint32_t first,count;
};

struct Bench {
    Gpu gpu;
    Sky current;
    Receiver water;
    TestSky baseline;
    int steps;

    void create(VkExtent2D dims, int n) {
        gpu.open();
        current.create(gpu,dims);
        water.create(gpu,current);
        baseline.create(gpu,current,{128,96});
        steps=n;
    }

    SkyFrame state(double h, double sun) const {
        Camera c{{0,0,h*1000}};
        Light beam{orientation(0,rad(sun)).forward};
        return current.frame(c,1.,beam);
    }

    void samples(const char *file) {
        std::vector<Trial> points;
        struct Set { SkyFrame frame; Query query; double level; };
        std::vector<Set> sets;
        for (double h : {.00001,.03,.9857964,1.59765,5.,12.,32.,75.}) {
            double level = h==1.59765 ? .7965 : .00001;
            double dip = deg(std::asin(air::horizon(h)));
            for (double sun : {-2.,.5,2.,7.,30.,51.,88.}) {
                auto source=state(h,sun);
                Query q{source.sun,float(std::asin(air::horizon(level))),source.direct.w,
                        uint32_t(points.size()),0};
                auto add=[&](double lat,double az){
                    auto ray=orientation(rad(az),rad(lat)).forward;
                    points.push_back({pack(ray),source.sun,h,level,lat,az,{}});
                    ++q.count;
                };
                for (double az : {0.,5.,10.21,30.,75.,90.,135.,170.,180.}) {
                    for (double offset : {-50.,-20.,-5.,-1.,-.25,-.04,-.01,-.004,-.001,.001,
                                          .004,.01,.04,.25,1.,5.,20.,50.})
                        add(dip+offset, az);
                    for (double elev : {.0,.4,1.,2.,4.,8.,10.28,15.,20.,28.08,35.,45.,60.,75.,85.,89.})
                        add(elev,az);
                    for(double dx : {-6.,-2.,-.3,0.,.3,2.,6.})
                        if (sun+dx<90) add(sun+dx,az);
                }
                sets.push_back({source,q,level*1000});
            }
        }
        Buffer input,results;
        input.create(gpu,points.size()*sizeof(F4),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
        results.create(gpu,points.size()*sizeof(Trial::Result),VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,true);
        auto rays=static_cast<F4*>(input.ptr);
        for(size_t i=0;i<points.size();++i)rays[i]=points[i].ray;
        Pass read;
        read.compute(gpu,"read.comp",{texture(baseline.view,gpu.linear),
                                      texture(water.view,gpu.linear),texture(current.view,gpu.linear),
                                      storage(input),storage(results)},sizeof(Query));
        auto cmd=gpu.begin();
        for(const auto &set:sets){
            current.draw(cmd,set.frame,steps);
            water.draw(cmd,current,set.frame,set.level);
            if(water.draw(cmd,current,set.frame,set.level))throw std::runtime_error("Cache miss");
            baseline.draw(cmd,set.frame,32);
            read.bind(cmd,0,&set.query);
            vkCmdDispatch(cmd,(set.query.count+63)/64,1,1);
        }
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
        auto data=static_cast<Trial::Result*>(results.ptr);
        for(size_t i=0;i<points.size();++i) {
            points[i].result=data[i];
            for(auto &v : {data[i].camera,data[i].water,data[i].other}){
                if(v.w!=1.f || !std::isfinite(length(v.xyz())) || v.x<0 || v.y<0 || v.z<0)
                    throw std::runtime_error("Invalid readback");
            }
        }
        FILE *out=std::fopen(file,"wb");
        if(!out) throw std::runtime_error("Cannot write");
        if(std::fwrite(points.data(),sizeof(Trial),points.size(),out)!=points.size() || std::fclose(out))
            throw std::runtime_error("Write failed");
        std::printf("%zu queries, %zu atmospheres, proposal %u×%u × %d\n",points.size(),sets.size(),
                    current.view.extent.width,current.view.extent.height,steps);
    }

    void timing(int n, bool twilight) {
        if(!n)return;
        Frames queue;
        queue.create(gpu);
        std::vector<Times> readings(n);
        constexpr int warm=120;
        for(int i=-warm;i<n;++i){
            double elevation = twilight ? 3.*std::sin(.03*i) : 30.+20*std::sin(.03*i);
            auto frame=state(1.+.5*std::sin(.1*i), elevation);
            auto &slot=queue.slots[(i+warm)%framesInFlight];
            slot.wait();
            if(i>=int(framesInFlight))readings[i-framesInFlight]=slot.report;
            auto cmd=slot.begin();
            // Rotate all three so launch overhead isn't charged to a single pass.
            for(int j=0;j<3;++j) {
                switch((j+i+warm)%3) {
                case 0:
                    baseline.draw(cmd,frame,32);
                    slot.mark("base"); break;
                case 1:
                    if(!water.draw(cmd,current,frame,0.))throw std::runtime_error("Unexpected cache hit");
                    slot.mark("receiver"); break;
                case 2:
                    current.draw(cmd,frame,steps);
                    slot.mark("candidate"); break;
                }
            }
            slot.submit();
        }
        queue.drain();
        for (int i=std::max(0,n-int(framesInFlight));i<n;++i)
            readings[i]=queue.slots[(i+warm)%framesInFlight].report;
        if(!readings.back().count) throw std::runtime_error("No GPU timer");
        for(std::string_view name:{"base","receiver","candidate"}){
            std::vector<double> t;
            for(const auto &f:readings){
                for(unsigned j=0;j<f.count;++j) if(f.names[j]==name)t.push_back(f.ms[j]*1000.);
            }
            if(t.size()!=size_t(n))throw std::runtime_error("Missing GPU records");
            std::sort(t.begin(),t.end());
            auto q=[&](double a){return t[size_t((t.size()-1)*a)];};
            std::printf("%-10s p50 %7.3f p95 %7.3f p99 %7.3f μs after %d warm, %d timed\n",
                        name.data(),q(.5),q(.95),q(.99),warm,n);
        }
    }
};
} // namespace

int main(int argc,char **argv)try{
    if(argc<2)throw std::runtime_error("skygpu FILE [steps width height frames [twilight]]");
    int steps=argc>2?std::atoi(argv[2]):20;
    auto width=argc>3?unsigned(std::atoi(argv[3])):96;
    auto height=argc>4?unsigned(std::atoi(argv[4])):96;
    int frames=argc>5?std::atoi(argv[5]):480;
    bool twilight=argc>6&&std::string_view(argv[6])=="twilight";
    if(steps<1 || steps>1024 || width<8 || width>512 || height<8 || height>512 ||
       frames<0 || frames>20000)throw std::runtime_error("Bad lab dimensions");
    Bench lab;
    lab.create({width,height},steps);
    lab.samples(argv[1]);
    lab.timing(frames,twilight);
}catch(const std::exception &e){
    std::fprintf(stderr,"%s\n",e.what());return 2;
}
