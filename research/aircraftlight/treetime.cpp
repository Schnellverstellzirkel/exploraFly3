#include "aircraftlight.cpp"
#include <chrono>
#include <cstdio>
using namespace fly;
using namespace fly::wyvern;
int main() {
    auto mesh=build();
    double costs[20];
    AircraftLight::Params params;
    for(double &time:costs){
        auto start=std::chrono::steady_clock::now();
        Tree tree(mesh,params);
        time=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        if(tree.nodes.size()<100) return 1;
    }
    std::sort(std::begin(costs),std::end(costs));
    printf("CPU tree · %d nodes %d faces %d vertices · min %.3f med %.3f p95 %.3f ms\n",params.nodes/2,params.faces,params.vertices,costs[0],costs[9],costs[18]);
}
