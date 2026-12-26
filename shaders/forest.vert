#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"

#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"

void main(){
    uvec2 group=groups[gl_InstanceIndex];
    uint i=uint(gl_VertexIndex)>>2;
    if(i>=(group.y>>22)){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    Stem t=rootAt(group.x+i,group.y);
    float limit=120.+float(t.seed>>27);
    float d2=dot(t.base,t.base);
    if(d2<limit*limit||d2>pixel.w*pixel.w){
        gl_Position=vec4(0.,0.,-1.,1.);
        return;
    }
    vec3 p=t.base;
    p.z-=dropAt(p.xy);
    vec3 toEye=-p-vec3(0.,0.,.5*t.height);
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    float radiusPixels=t.extent*inversesqrt(d2)/pixel.z;
    vec3 relative=boughProject(p,t.extent,t.height,t.kind,t.seed,corner,toEye,radiusPixels);
    gl_Position=project(lens,relative);
    gl_Position.z/=boughNearFactor(boughTile.w,boughView.w);
}
