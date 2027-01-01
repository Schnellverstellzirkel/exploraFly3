#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traffic.glsl"
layout(location=0) out vec3 relative;
layout(location=1) flat out int instance;
void main() {
    instance=gl_InstanceIndex;
    Pose p=poses[instance];
    // A conservative prism around the swept footprint. Rasterise only
    // the back faces so this works with an observer inside the volume.
    const vec2 uv[6]=vec2[](vec2(-1),vec2(1,-1),vec2(1),vec2(-1),vec2(1),vec2(-1,1));
    int face=gl_VertexIndex/6,axis=face/2;
    vec2 q=uv[gl_VertexIndex%6];
    vec3 c;
    c[axis]=float((face%2)*2-1);
    c[(axis+1)%3]=q.x;
    c[(axis+2)%3]=q.y*c[axis];
    vec2 off=.5*p.up.w*sweep(p);
    c.xy=off+c.xy*(vec2(p.right.w,p.forward.w)+abs(off)+.63);
    c.z*=.19;
    relative=p.origin.xyz+basis(p)*c;
    gl_Position=project(lens,relative);
}
