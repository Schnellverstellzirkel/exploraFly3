#include "scene.glsl"

layout(push_constant) uniform VillageFrame { vec4 pixelScale; };
const uint HOME=0u,BARN=1u,CABIN=2u,STORE=3u,BOAT=4u;
const uint SIDE=0u,GABLE=1u,TILES=2u,SOFFIT=3u,FASCIA=4u,BRICK=5u,
           CAP=6u,GUTTER=7u,TIMBER=8u,FOOTING=9u;
vec4 villageMeasures(uint q){
    return unpackUnorm4x8(q)*vec4(31.875,31.875,15.9375,15.9375);
}
mat2 villageAxes(uint q){
    vec2 u=unpackSnorm2x16(q);
    return mat2(u,vec2(-u.y,u.x));
}
bool hasChimney(uint use,vec4 m){
    return use==HOME || (use==CABIN && min(m.x,m.y)>2.7 && m.z>2.);
}
bool hasPorch(uint use,vec4 m) {
    return (use==HOME || use==CABIN) && m.x>=3.3 && m.z>2.8;
}
const vec2 stackAnchor=vec2(46,15)/127.;
