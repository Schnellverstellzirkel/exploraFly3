#version 460
#extension GL_GOOGLE_include_directive : require
#define GRADE_BINDING 3
#include "view.glsl"
#include "grid.glsl"
#include "erosion.glsl"
layout(binding=0) uniform sampler2D heights;
layout(binding=1,std430) readonly buffer Mesh { vec4 patches[]; };
layout(binding=2) uniform sampler2D lakeMask;
layout(binding=5,std430) readonly restrict buffer Exposure { uvec4 jointPages[4]; };
layout(push_constant) uniform View { Lens lens; GridFrame grid; vec4 limits; vec4 detail; };
#define JOINT_BINDING 4
#include "joint.glsl"
#include "joint_support.glsl"
#include "ridge_projection.glsl"

void main() {
    vec4 patchData=patches[gl_InstanceIndex];
    ivec2 ij=ivec2(gl_VertexIndex%17,gl_VertexIndex/17);
    vec2 cell=patchData.xy+vec2(ij)*.25;
    float h=erosionHeight(heights,grid,cell,lakeMask);
    gl_Position=projectRidge(vec4(relativeXY(grid,cell),h,jointWeight(cell)));
}
