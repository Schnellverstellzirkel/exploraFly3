#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "aircraftlight_glass.glsl"
struct Vertex {vec4 point;vec4 normal;vec4 param;};
layout(std430,binding=1) readonly buffer Mesh {Vertex vertices[];};
layout(location=0) out vec3 outward;
layout(location=1) flat out int laminated;
void main(){
    Vertex v=vertices[gl_VertexIndex];
    int kind=int(v.point.w);
    laminated=int(kind==WINDSCREEN);
    vec3 q=paneCoordinates(bodyAxes()*(v.point.xyz-canopyCentre));
    // Optical equipment inside the cabin is a separate glass family.
    if(kind!=WINDSCREEN && (kind!=GLASS || v.param.w>.5))q.z=-1.;
    gl_Position=vec4(2.*q.xy-1.,q.z,1.);
    outward=bodyAxes()*v.normal.xyz;
}
