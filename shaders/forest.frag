#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "botanics.glsl"

layout(location=0) in vec3 relative;
layout(location=1) in vec3 tangent;
layout(location=2) flat in vec3 eye;
layout(location=4) flat in uint seedKind;
layout(location=0) out vec4 color;

void main(){
    float uv2=dot(tangent,tangent);
    float d2=dot(eye,eye);
    float det=d2*(1.-uv2)+uv2;
    if(det<=0.)discard;
    // Recover the exact first surface along the ray through the quad.
    float travelBack=(uv2+sqrt(det))/(d2+uv2);
    vec3 q=mix(tangent,eye,travelBack);
    vec3 position=relative*(1.-travelBack);
    gl_FragDepth=gl_FragCoord.z/(1.-travelBack);
    uint kind=seedKind&3u;
    vec3 V=normalize(-relative);
    Botanical b=botanicsShell(q,V,sun.xyz,kind);
    color=forestLight(position,b.beam,b.sky);
}
