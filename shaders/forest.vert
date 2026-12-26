#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"

layout(location=0) out vec3 relative;
layout(location=1) out vec3 tangent;
layout(location=2) flat out vec3 eye;
layout(location=4) flat out uint seedKind;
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
    float reach=t.kind==0u?.425:(t.kind==1u?.302:.35);
    vec3 axis=vec3(t.extent,t.extent,t.height*reach);
    p.z+=t.height-axis.z;
    // In the stretched coordinate system the entire shell is a sphere.
    // The projected tangent cone intersects the plane through its centre
    // at a circle, for every camera inclination and lens shift.
    eye=-p/axis;
    vec3 v=normalize(eye);
    vec3 u=normalize(cross(v,abs(v.z)>.99999?vec3(0,1,0):vec3(0,0,1)));
    vec3 w=cross(u,v);
    vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
    tangent=(corner.x*u+corner.y*w)*inversesqrt(1.-1./dot(eye,eye));
    relative=p+tangent*axis;
    seedKind=t.kind|(t.seed&~3u);
    gl_Position=project(lens,relative);
}
