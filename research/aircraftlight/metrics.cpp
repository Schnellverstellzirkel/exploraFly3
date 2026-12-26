#include "oracle.hpp"
namespace {
struct Reference {
    uint32_t i[3];
    V3 w,n;
    double ao;
    std::array<double,8> sky;
    uint32_t kind;
};
const std::array up{zenith,east,north,-zenith,unit(V3{1,1,1}),unit(V3{1,-2,.35}),unit(V3{-.8,-.4,-1.2}),unit(V3{-.9,.2,.3})};
std::vector<Reference> sampleSurface(const Model &m,size_t count,int rays) {
    CpuTree bvh(m);
    std::vector<Reference> refs;
    std::mt19937 gen(458784278);
    auto rand=[&](){return (double(gen())+.5)/4294967296.;};
    std::vector<V3> directions;
    for(int k=0;k<2*rays;k++) {
        double z=(k+.5)/rays-1.,radius=std::sqrt(1.-z*z),angle=1.223 + k*pi*(3.-std::sqrt(5.));
        directions.push_back({radius*std::cos(angle),radius*std::sin(angle),z});
    }
    for(size_t probe=0;probe<count;++probe) {
        auto &t=bvh.faces[size_t(rand()*bvh.faces.size())];
        Reference ref{};
        double x=std::sqrt(rand()),y=rand();
        ref.w={1.-x,x*(1.-y),x*y};
        for(int j=0;j<3;j++) ref.i[j]=m.indices[t.first+j];
        V3 p=t.a*ref.w.x+t.b*ref.w.y+t.c*ref.w.z+unit(t.n)*4.e-6;
        ref.n=unit(m.vertices[ref.i[0]].normal.xyz()*ref.w.x+
                   m.vertices[ref.i[1]].normal.xyz()*ref.w.y+
                   m.vertices[ref.i[2]].normal.xyz()*ref.w.z);
        int mat=int(m.vertices[ref.i[0]].point.w);
        ref.kind=(mat==body||mat==wing||mat==fin||mat==tailplane||mat==finlet)?1:
                 std::abs(p.x)<.55&&std::abs(p.y)<1.55 && p.z>0.?2:3;
        double area=0.;
        for(auto d:directions) {
            double cos=dot(d,ref.n);
            if(cos<=0.)continue;
            area+=cos;
            if(bvh.hit({p,d,{1./d.x,1./d.y,1./d.z}})) continue;
            ref.ao+=cos;
            for(size_t j=0;j<up.size();j++)if(dot(d,up[j])>0.)ref.sky[j]+=cos;
        }
        ref.ao/=area;
        for(auto &v:ref.sky)v/=area;
        // A ray must be able to reach at least one exterior camera.
        if(ref.ao>0.)refs.push_back(ref);
    }
    return refs;
}
void assess(const Model &m,const std::vector<Reference> &refs,bool baked) {
    struct Result {Metric vis,sky,naive;};
    std::array<Result,4> report{};
    for(auto &r:refs) {
        auto normal=[&](uint32_t i){
            float w=m.vertices[i].normal.w;
            return baked?unpackLight(w):F4{0,0,0,w};
        };
        auto x=normal(r.i[0]),y=normal(r.i[1]),z=normal(r.i[2]);
        double area=x.w*r.w.x+y.w*r.w.y+z.w*r.w.z;
        V3 delta=x.xyz()*r.w.x+y.xyz()*r.w.y+z.xyz()*r.w.z;
        for(unsigned group:{0u,r.kind}) {
            auto &result=report[group];
            result.vis.add(area-r.ao);
            for(size_t j=0;j<up.size();j++) {
                double sky=.5+.5*dot(r.n,up[j]);
                double base=area*sky;
                double estimate=std::clamp(base+.75*dot(up[j],delta),std::max(0.,area+sky-1.),std::min(area,sky));
                result.sky.add(estimate-r.sky[j]);
                result.naive.add(base-r.sky[j]);
            }
        }
    }
    for(auto &r:report){
        printf(" %5zu: A %.4f %+6.4f, S %.4f / %.4f",r.vis.n,r.vis.rmse(),r.vis.bias(),r.sky.rmse(),r.naive.rmse());
    }
    puts("");
}
} // namespace
int main(int argc,char **argv)try{
    auto m=build();
    const char *path=".cache/aircraftlight/ref.bin";
    if(argc>1 && std::string(argv[1])=="compute"){
        std::vector<Reference> refs=sampleSurface(m,argc>2?std::atoi(argv[2]):2000,argc>3?std::atoi(argv[3]):512);
        FILE *f=fopen(path,"wb");
        if(!f)return 1;
        size_t n=m.vertices.size(),count=refs.size();
        fwrite(&n,sizeof n,1,f);
        fwrite(&count,sizeof count,1,f);
        fwrite(refs.data(),sizeof(Reference),count,f);
        fclose(f);
        printf("External camera accessible probes %zu from %zu vertices\n",count,n);
        assess(m,refs,false);
        return 0;
    }
    FILE *f=fopen(path,"rb");
    if(!f)return 1;
    size_t n,count;
    if(fread(&n,sizeof n,1,f)!=1||fread(&count,sizeof count,1,f)!=1||n!=m.vertices.size())throw std::runtime_error("Need updated reference");
    std::vector<Reference> refs(count);
    if(fread(refs.data(),sizeof(Reference),count,f)!=count) return 1;
    fclose(f);
    Gpu gpu;
    gpu.open();
    printf("    baseline           ");
    assess(m,refs,false);
    for(int i=1;i+2<argc;i+=3) {
        auto mesh=m;
        int rays=std::atoi(argv[i]);
        float probe=std::atof(argv[i+1]),gain=std::atof(argv[i+2]);
        auto r=evaluate(gpu,mesh,rays,probe,gain,false);
        printf("%3d %.3f %.3f %5.1f ms",rays,probe,gain,r.rays);
        assess(mesh,refs,true);
    }
}catch(const std::exception &e) {
    fprintf(stderr,"%s\n",e.what());return 2;
}
