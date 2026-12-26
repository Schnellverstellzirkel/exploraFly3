#version 460
#define GRADE_BINDING 3
#extension GL_GOOGLE_include_directive : require
#include "view.glsl"
#include "grid.glsl"
#include "erosion.glsl"

layout(binding=0) uniform sampler2D heights;
layout(binding=1,std430) readonly buffer Mesh { vec4 patches[]; };
layout(binding=2) uniform sampler2D lakeMask;
layout(push_constant) uniform View { Lens lens; GridFrame grid; vec4 limits; };

void main() {
    vec4 tile=patches[gl_InstanceIndex];
    ivec2 ij=ivec2(gl_VertexIndex%17,gl_VertexIndex/17);
    vec2 cell=tile.xy+vec2(ij)*tile.z;
    vec2 offset=relativeXY(grid,cell);
    float d=sqrt(max(limits.x,dot(offset,offset)));
    // A very small guard band makes the fine vertices snap before
    // the CPU swaps patches, even with float rounding at the split.
    float collapse=smoothstep(.75,.9998,d/tile.w);
    cell-=vec2(ij&1)*tile.z*collapse;
    // Both views evaluate the same bounded shape at the morphed location.
    // Survey anchors, sea and high lakes retain their exact shared perimeter.
    float h=tile.z>=1.||limits.z==0.?elevation(heights,grid,cell)
                                    :erosionHeight(heights,grid,cell,lakeMask);
    vec2 xy=relativeXY(grid,cell);
    gl_ClipDistance[0]=h-limits.y-(limits.y>0.?.22:0.);
    gl_Position=project(lens,vec3(xy,h-grid.eye.z-dropAt(xy)));
}
