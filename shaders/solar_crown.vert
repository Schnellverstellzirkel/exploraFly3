#version 460
#extension GL_GOOGLE_include_directive : require
#define SOLAR_CAPTURE
#define BOUGH_ATLAS_VERTEX
#include "solar.glsl"
#include "solar_write.glsl"
#include "tree_record.glsl"
#include "bough_atlas.glsl"
layout(binding=0,std430) readonly buffer Forest { uvec4 trees[]; };
layout(binding=3,std430) readonly buffer Caster { uvec2 refs[]; };
void main(){
    uvec2 ref=refs[uint(origin.z)+gl_InstanceIndex];
    Tree t=unpackTree(trees[ref.x],vec3(origin.xy,0.));
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    vec3 p=boughProjectShadow(t.base,t.radius,t.height,t.seed&3u,t.seed,corner,
                             light.xyz*1024.,t.radius*length(pageU.xyz)*tile.z*light.w);
    gl_Position=tilePosition(ref.y,p);
}
