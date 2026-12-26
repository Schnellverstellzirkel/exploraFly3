#include "projection.hpp"

namespace {
Model cylinder(int sides,double radius) {
    Model m;
    for(int i=0;i<sides;i++){
        double a=2*pi*i/sides;
        V3 n{std::cos(a),std::sin(a),0};
        for(double h:{-.5,.5}) m.vertices.push_back({pack(n*radius+zenith*h,body),pack(n,1.),{}});
        uint32_t j=2*i,k=2*((i+1)%sides);
        m.indices.insert(m.indices.end(),{j,k,j+1,j+1,k,k+1});
    }
    m.inside=uint32_t(m.indices.size());
    return m;
}
struct Record {
    Metric error,seam;
    void print() {
        printf(" %.5f/%.4f",error.rmse(),seam.maxAbs);
    }
};
void run(double radius,int sides){
    auto m=cylinder(sides,radius);
    CpuTree bvh(m);
    std::array<Record,5> scores{};
    for(int step=0;step<40;step++){
        double theta=2*pi*(step+.5)/(sides*40.);
        V3 sun=unit(V3{std::cos(theta),std::sin(theta),.19});
        Projection grid(sun,128,128*15.75/1024.,V3{.000216*step,.00286*step,-.00127*step},bvh,m.inside);
        std::array<double,5> first{},previous{};
        for(int i=0;i<sides;i++){
            const auto &a=m.vertices[2*i],&b=m.vertices[2*((i+1)%sides)];
            V3 facet=unit(a.normal.xyz()+b.normal.xyz());
            for(int j=0;j<=32;j++){
                double w=j/32.;
                V3 normal=unit((1.-w)*a.normal.xyz()+w*b.normal.xyz());
                V3 p=(1.-w)*a.point.xyz()+w*b.point.xyz()+zenith*.5;
                Receiver r{p,normal,facet,false};
                double expected=std::max(0.,dot(normal,sun));
                std::array<double,5> values{
                    grid.old(r),grid.plane(r,.025,.4,.25),grid.plane(r,.08,0.,.25,true),
                    grid.plane(r,.16,0.,.25,true),grid.plane(r,.25,0.,.25,true)};
                for(size_t k=0;k<scores.size();k++){
                    double lit=expected*values[k];
                    scores[k].error.add(lit-expected);
                    if(!i&&!j)first[k]=lit;
                    else if(!j)scores[k].seam.add(lit-previous[k]);
                    if(i==sides-1&&j==32)scores[k].seam.add(lit-first[k]);
                    previous[k]=lit;
                }
            }
        }
    }
    printf("%3.0f mm %2d sides",1000*radius,sides);
    for(auto &r:scores)r.print();
    puts("");
}
} // namespace
int main(){
    puts("Convex cylinder direct throughput RMSE / maximum absolute shared-edge jump. Original, facet plane, continuous bias .08 .16 .25");
    for(double radius:{.009,.030,.1,.4})for(int count:{8,12,24})run(radius,count);
}
