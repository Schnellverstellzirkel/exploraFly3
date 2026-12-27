#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#define BOUGH_ATLAS_VERTEX
#include "solar.glsl"
#include "tree_record.glsl"
#include "bough_atlas.glsl"
layout(binding=0,std430) readonly buffer Forest { uvec4 trees[]; };
void main(){
    Tree t=unpackTree(trees[gl_InstanceIndex],vec3(origin.xy,0.));
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    vec3 p=boughProjectShadow(t.base,t.radius,t.height,t.seed&3u,t.seed,corner,
                             light.xyz*1024.,t.radius/plane.w);
    gl_Position=lightSpace(p);
}
