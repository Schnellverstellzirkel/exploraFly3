#include "scene.glsl"
#include "pages.glsl"

struct Clast {
    vec4 root;
    uvec4 data;
};
layout(push_constant) uniform Shore {
    PageEye eye;
    vec4 limits; // maximum range, metres per diameter, inverse framebuffer dimensions
#ifdef SHORE_PLACE
    vec4 detail; // fracture gains and inverse terminal patch range
#endif
};

#ifdef SHORE_PLACE
layout(std430,binding=1) buffer Stream {
#else
layout(std430,binding=1) readonly buffer Stream {
#endif
    uint indices,count,firstIndex,vertexOffset,base;
    uint quadVertices,contacts,firstVertex,firstInstance;
    uint bushIndices,bushCount,bushFirst,bushOffset,bushBase;
    uint hasPlots,hasBuildings;
    uint shootIndices,shootCount,shootFirst,shootOffset,shootBase;
    uint shootBatches[163835];
    Clast clasts[];
};

// Plants grow down from the other end of the stream. The shared capacity
// follows from at most one emission per spatial candidate.
uint bushAddress(uint i) {
    return uint(clasts.length())-1u-i;
}

#ifndef SHORE_PLACE
#ifdef SHORE_BUSH
layout(std430,binding=2) readonly buffer Foliage {
    vec4 centres[24*6];
    uvec4 twigs[];
};
#else
layout(std430,binding=2) readonly buffer Geometry {
    uvec4 shape[128*24];
    vec4 planes[128*14];
    vec4 bounds[128*2];
};
#endif
mat3 support(uvec4 data) {
    vec3 n=normalize(unpackSnorm4x8(data.y).xyz);
    vec3 x=unpackSnorm4x8(data.x).xyz;
    x=normalize(x-n*dot(n,x));
    return mat3(x,cross(n,x),n);
}
// Optical density fitted to the independently rasterized 3D stool.
// One model drives both light intercepted at the soil and on its way
// through the six local crowns. z is the absolute local solar elevation sine.
const vec3 heathRadii=vec3(.20,.20,.14);
float heathDensity(float z) {
    return 3.2+z*(1.92*z-1.68);
}
uint shrubVariant(uvec4 data) {
    return (data.w&0xff0000u)!=0u?16u+(data.z&7u):data.z&15u;
}
// A mat of dwarf shrubs follows the ledge. Tall shoots turn toward
// the sky. Use the same basis for geometry and its sun projection.
mat3 growth(mat3 ground,uvec4 plant) {
    float vigor=unpackUnorm4x8(plant.w).z;
    float turn=vigor>0.?.08+.26*vigor:.66;
    vec3 n=normalize(mix(ground[2],vec3(0.,0.,1.),turn));
    vec3 x=normalize(ground[0]-n*dot(n,ground[0]));
    return mat3(x,cross(n,x),n);
}
vec2 leafMask(uint index,vec3 p,vec3 light) {
    // Stable orthonormal basis for the ray in plant coordinates.
    float s=light.z<0.?-1.:1.;
    vec2 h=-light.xy/(s+light.z);
    vec3 u=vec3(1.+s*light.x*h.x,s*light.x*h.y,-s*light.x);
    vec3 v=vec3(light.x*h.y,s+light.y*h.y,-light.y);
    vec2 tile=vec2(index%26u,index/26u);
    return (tile+.5+vec2(dot(p,u),dot(p,v))*(1./1.64))/vec2(26.,33.);
}
#ifdef SHORE_BUSH
// 7 and 13 are multiplicative inverses modulo 30. Visit opposite
// whorls in succession so a whole stem never changes representation.
uint shootRank(uint number,uint seed) {
    return ((number+30u-(seed&15u))*13u)%30u;
}

uint shootNumber(uint rank,uint seed) {
    return (rank*7u+(seed&15u))%30u;
}

vec3 windBend(vec3 shoot,uint packed,mat3 axes) {
    vec3 local=axes*shoot;
    float height=max(0.,shoot.z);
    local.xy+=unpackSnorm4x8(packed).zw*(.15*height*height);
    return local;
}
#endif
#endif
