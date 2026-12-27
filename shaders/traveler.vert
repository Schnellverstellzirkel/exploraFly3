#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traveler.inc"
struct Vertex { vec4 point,normal,coordinates; };
layout(binding=1,std430) readonly buffer Mesh { Vertex mesh[]; };
layout(location=0) out vec3 local;
layout(location=1) out vec3 normal;
layout(location=2) out vec2 tex;
layout(location=3) flat out int part;
layout(location=4) noperspective out vec2 scan;
layout(location=5) out float seatDistance;
void main(){
    Vertex v=mesh[gl_VertexIndex];
    local=v.point.xyz;
    normal=v.normal.xyz;
    tex=v.coordinates.xy;
    seatDistance=v.coordinates.z;
    part=int(v.point.w);
    if(part==CompassFace)tex=vec2(sin(tex.x*6.2831853),cos(tex.x*6.2831853))*tex.y;
    gl_Position=project(lens,cabinAxes()*(local-pilot()));
    scan=.5*(gl_Position.xy/gl_Position.w+lens.offset.xy);
}
