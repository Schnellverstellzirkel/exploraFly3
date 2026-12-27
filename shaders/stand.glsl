#include "approach.glsl"
layout(push_constant) uniform Viewport {
    vec4 pixel;  // 1/size, tree count, zero for multi-draw or fallback batch + 1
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
#ifdef STAND_COMPUTE
// Each block handles 128 contiguous source identifiers. At a transition
// one tree can belong to two adjacent levels. 36..47 encode an atlas
// entry followed by a branch template. 63 is the empty tag.
const uint proxy=36u, absent=63u;
uint layer(uint tag){return min(tag,proxy);}
uint incoming(uint tag){return tag<proxy?tag-1u:(tag-proxy)*3u+2u;}
uint row(uint bin){return uint(pixel.z)+bin*gl_NumWorkGroups.x+gl_WorkGroupID.x;}
#else
Tree instance(uint invocation,out float fade){
    if(pixel.w>0.)invocation+=bins[uint(pixel.w)-1u].base;
    uint entry=entries[invocation];
    fade=float(bitfieldExtract(int(entry),20,12))/2047.;
    return decodeTree(entry&0xfffffu);
}
#endif
