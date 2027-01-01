// The same layout is consumed by draw-indirect, the parent strip and
// the detailed assembly. First words match Sprigs::Record.
struct TipDraw {uint indices, count, first, base, firstInstance;};
struct Shoot {
    vec4 origin;
    vec3 side; float tint;
    vec3 axis; uint access;
    vec3 depth; uint gradients;
    uvec4 parent;
};
const uint seats=64u, socketCap=4096u, tipCap=2048u;
const float sectionStep=13., strandStep=sectionStep+7.;
layout(std430,binding=13)
#ifndef GROW_SPRIGS
readonly
#endif
buffer SprigData {
    TipDraw draws[14];
    uint cost[128];
    uint groupsX,groupsY,groupsZ,live;
    uvec2 pad;
    uint detail[seats*socketCap];
    uint candidates[seats*socketCap];
    Shoot shoots[14*tipCap];
} terminal;
#ifdef FOREST_VERTEX
layout(std430,binding=12) readonly buffer SocketLinks {uint links[];};
uint seatOf(uint id) {return uint(groups.length())-2*seats+2*id;}
#endif
