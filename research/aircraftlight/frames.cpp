#include "views.hpp"
int main(int argc,char **argv)try{
    if(argc<2)throw std::runtime_error("frames pathprefix [timedFrames [width]]");
    int n=argc>2?atoi(argv[2]):0;
    uint32_t width=argc>3?atoi(argv[3]):1152;
    VkExtent2D size{width,width*9/16};
    Gpu gpu;
    gpu.open();
    Terrain field;
    field.loadFjord();
    Renderer renderer;
    renderer.create(gpu,field,size);
    Frames queue;
    queue.create(gpu,true);
    Buffer copy;
    copy.create(gpu,4ull*size.width*size.height,VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    for(auto &pose:studies){
        Scene scene=setup(pose);
        auto cmd=gpu.begin();
        renderer.record(cmd,0,field,scene);
        renderer.final.readback(cmd,copy);
        gpu.finish(cmd);
        savePng((std::string(argv[1])+pose.tag+".png").c_str(),size,copy);
        if(n<4)continue;
        std::vector<double> shadow,draw;
        auto sample=[&](const Times &t){
            for(unsigned j=0;j<t.count;j++){
                if(std::string_view(t.names[j])=="hull shadow")shadow.push_back(t.ms[j]);
                if(std::string_view(t.names[j])=="Wyvern")draw.push_back(t.ms[j]);
            }
        };
        constexpr int warm=10;
        for(int i=0;i<n+warm;i++){
            auto &frame=queue.slots[i%framesInFlight];
            frame.wait();
            if(i>=warm+int(framesInFlight))sample(frame.report);
            scene.time=i/240.;
            scene.aircraft.frontAngle=scene.time*scene.aircraft.rpm*pi/30.;
            scene.aircraft.rearAngle=wyvern::rearOffset-scene.aircraft.frontAngle;
            auto batch=frame.begin();
            renderer.record(batch,frame.index,field,scene,&frame);
            frame.submit();
        }
        queue.drain();
        for(auto &slot:queue.slots)sample(slot.report);
        auto output=[&](const char *name,std::vector<double>&x){
            if(x.size()!=size_t(n))throw std::runtime_error("incomplete timestamp set");
            std::sort(x.begin(),x.end());
            printf("%s %s %.4f %.4f %.4f\n",pose.tag,name,x[(n-1)/2],x[(n-1)*95/100],x.back());
        };
        output("shadow",shadow);
        output("draw",draw);
    }
    puts("Terrain adapted from © Kartverket (CC BY 4.0)");
}catch(const std::exception&e){
    fprintf(stderr,"%s\n",e.what());return 2;
}
