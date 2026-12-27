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

#include "tree_record.glsl"
Tree decodeTree(uint index){
    Tree t=unpackTree(trees[index],vec3(origin.xy,0.));
    t.base-=observer.xyz;
    return t;
}
#ifndef STAND_COMPUTE
Tree instance(uint invocation,out float fade){
    uint entry=entries[invocation+uint(pixel.w)];
    fade=float(bitfieldExtract(int(entry),20,12))/2047.;
    return decodeTree(entry&0xfffffu);
}
#endif
