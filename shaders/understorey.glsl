#include "scene.glsl"

struct Batch {
    uint indexCount,instanceCount,firstIndex,vertexOffset,firstInstance;
    uint start,firstVertex,step;
    float radius;
    uint pad0,pad1,pad2;
};
struct Colony {
    vec4 root;
    uvec4 attributes;
};
#ifdef PLACEMENT
layout(std430,binding=1) buffer GroundCover {
#else
layout(std430,binding=1) readonly buffer GroundCover {
#endif
    Batch batches[3];
    Colony colonies[];
};
