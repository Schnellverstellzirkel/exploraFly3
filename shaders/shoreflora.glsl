#include "scene.glsl"
#include "pages.glsl"

struct Clast {
    vec4 root;
    uvec4 data;
};
layout(push_constant) uniform Shore {
    PageEye eye;
    vec4 limits; // maximum range, metres per diameter, inverse framebuffer dimensions
};

#ifdef SHORE_PLACE
layout(std430,binding=1) buffer Stream {
#else
layout(std430,binding=1) readonly buffer Stream {
#endif
    uint indices,count,firstIndex,vertexOffset,base;
    uint quadVertices,contacts,firstVertex,firstInstance;
    uint reserved0,reserved1,reserved2;
    Clast clasts[];
};

#ifndef SHORE_PLACE
layout(std430,binding=2) readonly buffer Geometry {
    uvec4 shape[64*24];
    vec4 planes[64*14];
    vec4 bounds[64*2];
};
mat3 support(uvec4 data) {
    vec3 n=normalize(unpackSnorm4x8(data.y).xyz);
    vec3 x=unpackSnorm4x8(data.x).xyz;
    x=normalize(x-n*dot(n,x));
    return mat3(x,cross(n,x),n);
}
float hostReflectance(vec4 cover) {
    float growth=clamp((cover.w-.08)/.76,0.,1.);
    float relative=clamp(.4*cover.x*cover.x/mix(.13,.056,growth),.48,1.82);
    return mix(1.,relative,.5);
}
#endif
