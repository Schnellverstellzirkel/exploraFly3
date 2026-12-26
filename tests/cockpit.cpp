#include "cockpit.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
using namespace fly;
using namespace fly::wyvern;

namespace {
void require(bool ok,const char *reason) {
    if(!ok) throw std::runtime_error(reason);
}

double hit(V3 ray,V3 a,V3 b,V3 c) {
    V3 x=b-a, y=c-a, r=eye-a;
    double d=dot(ray,cross(x,y));
    if(std::abs(d)<1e-14)return 2.;
    double t=-dot(r,cross(x,y))/d;
    if(t<0. || t>1.) return 2.;
    double u=dot(ray,cross(r,y))/d;
    double v=dot(ray,cross(x,r))/d;
    return u>=0.&&v>=0.&&u+v<=1. ? t:2.;
}

void faces(bool timing) {
    Lettering letters;
    Faces printed(letters);
    require(printed.atlas.size()==2795520,"mip chain bytes");
    int n=0;
    for(int id=0;id<=undercarriage;++id) {
        if(id==standby)continue;
        int tile=id<8?256:128, q=id<8?id:id-8;
        int ox=tile*(q%(Faces::width/tile)), oy=tile*(q/(Faces::width/tile));
        int ch=id<8?0:2;
        uint64_t energy=0;
        for(int y=0;y<tile;++y) for(int x=0;x<tile;++x) {
            int k=((oy+y)*Faces::width+ox+x)*4+ch;
            int ink=printed.atlas[k]+printed.atlas[k+1];
            if(x<2 || y<2 || x>=tile-2 || y>=tile-2)require(ink==0,"scale crosses tile border");
            energy+=ink;
        }
        require(energy>tile*64u,"empty printed scale");
        ++n;
    }
    printf("%d dial scales, %zu bytes including six mips\n",n,printed.atlas.size());
    if(timing) {
        std::vector<double> results;
        unsigned checksum=0;
        for(int i=0;i<36;++i) {
            auto begin=std::chrono::steady_clock::now();
            Faces fresh(letters);
            auto end=std::chrono::steady_clock::now();
            if(i>=2)results.push_back(std::chrono::duration<double,std::milli>(end-begin).count());
            for (size_t j=0;j<fresh.atlas.size();j+=251)checksum+=fresh.atlas[j];
        }
        std::sort(results.begin(),results.end());
        printf("Atlas median %.3f ms, p95 %.3f ms checksum %u\n",results[17],results[31],checksum);
    }
}

void interior(bool timing) {
    Builder b;
    b.cockpit();
    require(b.part==0 && b.detail==0 && b.occlusion==1,"state leaked after instrument panel");
    require(b.indices.size()%3==0,"triangle index count");
    printf("Cabin %zu vertices, %zu triangles, %zu B\n",b.vertices.size(),b.indices.size()/3,
            b.vertices.size()*sizeof(Vertex)+b.indices.size()*4);
    int reverse=0, collapsed=0;
    for(auto &v:b.vertices) {
        require(std::isfinite(norm2(v.point.xyz())),"non-finite cabin vertex");
        require(std::isfinite(norm2(v.param.xyz())) && std::isfinite(v.param.w),"non-finite cabin UV");
        require(std::abs(norm2(v.normal.xyz())-1)<1e-5,"bad cabin normal");
        require(v.normal.w>=0. && v.normal.w<=1.,"bad cabin AO");
    }
    for(size_t i=0;i<b.indices.size();i+=3) {
        auto &u=b.vertices.at(b.indices[i]),&v=b.vertices.at(b.indices[i+1]),&w=b.vertices.at(b.indices[i+2]);
        require(u.point.w==v.point.w&&u.point.w==w.point.w,"finish changes within triangle");
        require(u.param.z==v.param.z&&u.param.z==w.param.z,"moving part changes within triangle");
        V3 a=u.point.xyz(),r=v.point.xyz()-a, t=w.point.xyz()-a, n=cross(r,t);
        if(norm2(n)<1e-22) ++collapsed;
        else if(dot(unit(n),u.normal.xyz()+v.normal.xyz()+w.normal.xyz())<-.05)++reverse;
    }
    printf("Reversed %d, collapsed %d\n",reverse,collapsed);
    require(!reverse && !collapsed,"bad cabin triangle");
    std::array<int,40> count{};
    for(auto &v:b.vertices) {
        if(int(v.point.w)!=dial || v.param.x!=.5f||v.param.y!=.5f)continue;
        int id=int(v.param.w);
        count.at(id)++;
        double t=1.;
        int owner=-1,detail=-1;
        V3 ray=v.point.xyz()-eye;
        for(size_t i=0;i<b.indices.size();i+=3) {
            auto &u=b.vertices[b.indices[i]];
            double d=hit(ray,u.point.xyz(),b.vertices[b.indices[i+1]].point.xyz(),
                         b.vertices[b.indices[i+2]].point.xyz());
            if(d<t) {
                t=d;
                owner=int(u.point.w);
                detail=int(u.param.w);
            }
        }
        if(t<.9998 || timing)
            printf("face %d at (%.4f,%.4f,%.4f) t %.6f first %d.%d\n",id,v.point.x,v.point.y,
                v.point.z,t,owner,detail);
        if(id==undercarriage) require(owner==rocker,"gear indicator knob missing");
        else require(t>=.9998,"obscured central point on instrument");
    }
    for(int id:{airspeed,horizonBall,variometer,altimeter,compassCard,turnSlip,engineSpeed,mach,
                torque,radioHeight,contactHeight})require(count.at(id)==1,"missing core gauge");
    if(timing) {
        std::vector<double> durations;
        for(int pass=0;pass<33;++pass) {
            b.vertices.clear(); b.indices.clear();
            auto start=std::chrono::steady_clock::now();
            b.cockpit();
            auto end=std::chrono::steady_clock::now();
            if(pass)durations.push_back(std::chrono::duration<double,std::milli>(end-start).count());
        }
        std::sort(durations.begin(),durations.end());
        printf("Cabin generation median %.3f ms, p95 %.3f ms\n",durations[16],durations[29]);
    }
}
}
int main(int argc,char **) try {
    faces(argc>1);
    interior(argc>1);
} catch(const std::exception &error) {
    std::fprintf(stderr,"%s\n",error.what());
    return 1;
}
