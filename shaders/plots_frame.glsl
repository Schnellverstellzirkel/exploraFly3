#include "scene.glsl"
layout(push_constant) uniform FarmFrame { vec4 pixel; };
const uint POST=0u,GATE=1u,BALE=2u,BRACE=3u;
const uint WOOD=0u,ENDGRAIN=1u,CERAMIC=2u,PIN=3u,ZINC=4u,LATCH=5u,HINGE=6u,FILM=7u;
const float invPi=.31830988618379;
struct Farm { vec4 origin; vec4 axis; vec4 link; };
#ifdef PLOTS_VERTEX
layout(binding=1,std430) readonly buffer FarmRecords { Farm item[]; };
#endif
mat2 farmAxes(vec2 t){return mat2(t,vec2(-t.y,t.x));}
vec2 seedOf(uint id){return vec2((id>>8u)&255u,id>>16u)*(1./255.);}
float sat(float x){return clamp(x,0.,1.);}
float sq(float x){return x*x;}
vec3 stakeDye(uint id){
    vec2 h=seedOf(id);
    return mix(vec3(.107,.067,.039),vec3(.212,.186,.139),h.x)*(.83+.29*h.y);
}
