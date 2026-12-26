#include "scene.glsl"

// One compact record per basal shoot. Root coordinates are eye-relative.
// The header is one VkDrawIndexedIndirectCommand plus std430 alignment.
struct Tiller { vec4 root; uvec4 payload; };
layout(push_constant) uniform TuftScreen { vec4 limits; };
#ifdef TUFT_PLACEMENT
layout(std430,binding=1) buffer Tufts {
#else
layout(std430,binding=1) readonly buffer Tufts {
#endif
    uint indexCount,instanceCount,firstIndex,vertexOffset,firstInstance;
    Tiller heads[];
};
