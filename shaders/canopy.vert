#version 460
#extension GL_GOOGLE_include_directive : require
#define BOUGH_ATLAS_VERTEX
#include "stand.glsl"
#include "airfield_light.glsl"
#include "bough_atlas.glsl"
layout(location=3) flat out float fade;
layout(location=4) flat out uint seed;
layout(location=5) flat out vec4 air;
layout(location=6) out vec3 relative;
void main(){
    Tree t=instance(gl_InstanceIndex,fade);
    seed=t.seed;
    vec3 eye=-t.base-vec3(0.,0.,.5*t.height);
    air=interpolatedAir(-eye);
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    float radius=t.radius/(length(eye)*lens.up.w*2.*pixel.y);
    vec3 p=boughProject(t.base,t.radius,t.height,t.seed&3u,t.seed,corner,eye,radius,pixel.y);
    relative=p;
    gl_Position=project(lens,p);
    gl_Position.z/=boughEye.w;
}
