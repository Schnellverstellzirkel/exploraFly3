#include "approach.glsl"
layout(push_constant) uniform Viewport {
    vec4 pixel;  // 1/size, tree count, optional indirect base
    vec4 origin;
};

struct Batch { uint count, instances, index, vertex, start, base; };
layout(binding=1,std430) readonly buffer Survey { uvec4 trees[]; };
layout(binding=2,std430)
#ifndef STAND_COMPUTE
readonly
#endif
buffer Stream {
    Batch bins[37];
    uint entries[];
};

struct Tree { vec3 base; float height, radius; uint seed; };

Tree decodeTree(uint index){
    uvec4 t=trees[index];
    vec2 xy=origin.xy+vec2(t.x&65535u,t.x>>16)*(1./16.);
    vec3 base=vec3(xy,uintBitsToFloat(t.z))-observer.xyz;
    return Tree(base,float(t.y&65535u)/256.,float(t.y>>16)/256.,t.w);
}
#ifndef STAND_COMPUTE
Tree instance(uint invocation,out float fade){
    uint entry=entries[invocation+uint(pixel.w)];
    fade=float(bitfieldExtract(int(entry),20,12))/2047.;
    return decodeTree(entry&0xfffffu);
}
#endif
