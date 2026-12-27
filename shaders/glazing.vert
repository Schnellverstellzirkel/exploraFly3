#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "shadow.glsl"
#define CLOUD_LIGHT_BINDING 5
#include "cloudlight.glsl"

struct Vertex {vec4 point;vec4 normal;vec4 param;};
layout(std430,binding=1) readonly buffer Mesh {Vertex vertices[];};
layout(binding=3) uniform sampler2D occlusion;
layout(location=0) out vec3 localPos;
layout(location=1) out vec3 relative;
layout(location=2) out vec3 normal;
layout(location=3) out vec4 details;
layout(location=4) flat out int material;
layout(location=5) flat out float canopyMacroVis;

void main(){
    // The clear sheets and sight are fixed to the cabin. Only the
    // observer and lighting move independently in these draws.
    Vertex v=vertices[gl_VertexIndex];
    localPos=v.point.xyz;
    material=int(v.point.w);
    details=v.param;
    relative=bodyAxes()*localPos+craft.origin.xyz;
    normal=bodyAxes()*v.normal.xyz;
    gl_Position=project(lens,relative);

    // Every sample on the canopy uses the same long-range visibility.
    // Keep fine self-shadow and directional wear in the pixel shader.
    vec3 centre=craft.origin.xyz+craft.up.xyz*1.28+craft.forward.xyz*.20;
    float z=grid.eye.z+centre.z;
    canopyMacroVis=cloudLight(centre.xy,z);
    if(canopyMacroVis>.001)
        canopyMacroVis*=airLight(occlusion,gridPoint(grid,centre.xy),z);
}
