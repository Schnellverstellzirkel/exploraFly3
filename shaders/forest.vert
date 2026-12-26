#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"

#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"

layout(location=6) flat out vec2 treeFade;

void main(){
    uvec2 group=groups[gl_InstanceIndex];
    uint i=uint(gl_VertexIndex)>>2;
    if(i>=(group.y>>22)){
        gl_Position=vec4(0.,0.,-1.,1.);
        treeFade=vec2(0.);
        return;
    }
    Stem t=rootAt(group.x+i,group.y);
    float limit=forestLimit(t.seed);
    float fadeStart=forestFadeStart(limit);
    // Stagger each tree's far horizon fade organically across [0.62*range, range]
    // so distant mountainsides dissolve tree-by-tree with zero marching pop-in wall.
    float farEnd=pixel.w*mix(.76,1.,forestFarJitter(t.seed));
    float farStart=farEnd-pixel.w*.14;
    float d2=dot(t.base,t.base);
    if(d2<fadeStart*fadeStart||d2>=farEnd*farEnd){
        gl_Position=vec4(0.,0.,-1.,1.);
        treeFade=vec2(0.);
        return;
    }
    float d=sqrt(d2);
    treeFade=vec2(d<limit?forestFadeFactor(d,limit):1.,
                  d>farStart?(1.-smoothstep(farStart,farEnd,d)):1.);
    vec3 p=t.base;
    p.z-=dropAt(p.xy);
    vec3 toEye=-p-vec3(0.,0.,.5*t.height);
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    float radiusPixels=t.extent/max(d,1e-3)/pixel.z;
    vec3 relative=boughProject(p,t.extent,t.height,t.kind,t.seed,corner,toEye,radiusPixels);
    gl_Position=project(lens,relative);
    gl_Position.z/=uintBitsToFloat(boughPack.y);
}
