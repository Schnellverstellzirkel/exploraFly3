#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"
// Orthographic view of the same stems and branch projections as the camera.
void main(){
    uvec2 group=groups[gl_InstanceIndex];
    uint i=uint(gl_VertexIndex)>>2;
    if(i>=(group.y>>22)) {
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    Stem t=rootAt(group.x+i,group.y);
    vec3 root=t.base;
    root.z-=dropAt(root.xy);
    vec3 base=root-groveCentre.xyz;
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    float texelsPerMetre=.5*length(groveX.xyz)/groveY.w;
    vec3 p=boughProjectShadow(base,t.extent,t.height,t.kind,t.seed,corner,sun.xyz*1024.,
                              t.extent*texelsPerMetre);
    gl_Position=vec4(dot(groveX.xyz,p),dot(groveY.xyz,p),.5+dot(sun.xyz,p)*groveX.w,1.);
}
