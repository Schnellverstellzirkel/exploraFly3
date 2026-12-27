#include "scene.glsl"

struct Batch {
    uint indexCount,instanceCount,firstIndex,vertexOffset,firstInstance;
    uint start,firstVertex,step;
    float radius;
    uint end,hidden,pad;
    uvec4 footprint;
    uint casterIndices,casters,firstCaster,casterBase,casterStart;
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

// The camera consumes a dense prefix. The light sees both ends of
// the same storage. A site can enter exactly one of the two sequences.
uint colonyRow(Batch batch,uint id) {
    return id<batch.instanceCount ? batch.start+id : batch.end-1u-(id-batch.instanceCount);
}

mat3 growthFrame(uint kind,vec2 axis,vec2 normal) {
    // Rotate from vertical into the growth direction. The trunk tends
    // upright while low herbs lie more nearly parallel to a steep bank.
    vec3 pole=vec3(normal,sqrt(max(.0,1.-dot(normal,normal))));
    pole=normalize(mix(vec3(0,0,1),pole,kind==0u?.47:.79));
    mat3 pose=mat3(vec3(1.,0.,-pole.x),vec3(0.,1.,-pole.y),pole);
    vec2 a=pole.xy/(1.+pole.z);
    pose[0].xy-=pole.x*a;
    pose[1].xy-=pole.y*a;
    return pose*mat3(vec3(axis,0.),vec3(-axis.y,axis.x,0.),vec3(0,0,1));
}
