#include "pane_reference.hpp"
int main(int argc,char **argv){
    auto mesh=build();
    CpuTree tree(mesh);
    Canopy canopy(mesh);
    auto probes=receivers(mesh,tree,canopy,argc>1?std::atoi(argv[1]):1000,argc>2?std::atoi(argv[2]):256);
    Metric escaped,transmitted;
    for(auto &r:probes){escaped.add(r.visible);transmitted.add(r.through);}
    printf("%zu pane triangles, %zu samples · sky visibility %.6f, optically transmitted %.6f, ratio %.6f\n",canopy.bvh.faces.size(),probes.size(),escaped.bias(),transmitted.bias(),transmitted.bias()/escaped.bias());
    Metric open,mean,small,medium,large,small2,medium2,large2;
    size_t blocked=0;
    for(int i=0;i<24;i++) {
        double angle=2.39996323*i+.23,z=(i+.5)/24.,radius=std::sqrt(1.-z*z);
        V3 sun{radius*std::cos(angle),radius*std::sin(angle),z};
        SheetMap a(sun,64,canopy),b(sun,96,canopy),c(sun,128,canopy);
        for(auto &r:probes) {
            double mu=dot(r.normal,sun);
            if(mu<=0.||dot(r.facet,sun)<=0.||tree.hit({r.p,sun,{1./sun.x,1./sun.y,1./sun.z}}))continue;
            auto truth=canopy.trace(r.p,sun).flux;
            blocked+=truth<1.;
            open.add(mu*(1.-truth));
            mean.add(mu*(r.through/r.visible-truth));
            small.add(mu*(a.shade(r.p,false)-truth));
            medium.add(mu*(b.shade(r.p,false)-truth));
            large.add(mu*(c.shade(r.p,false)-truth));
            small2.add(mu*(a.shade(r.p,true)-truth));
            medium2.add(mu*(b.shade(r.p,true)-truth));
            large2.add(mu*(c.shade(r.p,true)-truth));
        }
    }
    printf("%zu sunlight samples, %zu through glass · RMS (bias), open, mean, single layer 64/96/128, two layers\n",open.n,blocked);
    for(auto &m:{open,mean,small,medium,large,small2,medium2,large2}) printf(" %.5f (%+.5f)",m.rmse(),m.bias());
    puts("");
}
