#version 460
#extension GL_GOOGLE_include_directive : require
#define STRIPS 0
#define STRIPS_ACCESS readonly
#include "view.glsl"
#include "grid.glsl"
#include "strips.glsl"
layout(push_constant) uniform View { Lens lens; GridFrame grid; vec4 limits; vec4 detail; };
#define JOINT_BINDING 1
#include "joint.glsl"

vec2 ledge(vec4 p) {
    if(p.w<=0.)return p.xy;
    return p.xy+warp(p.xyz,p.w);
}

void main(){
    int k=gl_VertexIndex>>16;
    Triangle t=strips[address[maxStrips*k+gl_InstanceIndex]];
    int i=gl_VertexIndex&255, j=(gl_VertexIndex>>8)&255;
    // Only the two edge endpoints set its resolution. Turn redundant
    // boundary samples into degenerate triangles at a transition.
    // Even a perfectly collinear T-junction can leave a subpixel gap
    // after viewport coordinates are snapped to the raster grid.
    int u=32-i-j;
    if(k>0 && (i==0 || j==0 || u==0)) {
        vec4 a=(u==0)?t.b:t.a, b=(j==0)?t.b:t.c;
        int s=j==0?i:j;
        if(s>0 && s<32) {
            vec3 centre=.5*(a.xyz+b.xyz);
            centre.z-=grid.eye.z;
            float radius=length(centre);
            float f=2.5/max(.0001,radius*detail.w);
            int l=max(a.w,b.w)>0.?int(clamp(ceil(log2(f)),0.,5.)):0;
            int pitch=32>>l;
            s=(s+(pitch>>1))&(-pitch);
            if(j==0)i=s;
            else j=s;
            if(u==0)i=32-j;
        }
    }
    precise vec4 q=(float(32-i-j)*t.a+float(i)*t.b+float(j)*t.c)*(1./32.);
    precise vec2 xy=ledge(q);
    // New samples are born on the parent edge. Their barycentric
    // parity identifies that edge without an adjacency map.
    int bit=findLSB(i|j|32);
    if(bit<5 && q.w>0.) {
        float d=length(vec3(q.xy,q.z-grid.eye.z));
        float r=d*detail.w*float(16>>bit)/2.5;
        if(r>.72){
            vec4 x=t.b-t.a,y=t.c-t.a;
            int m=1<<bit;
            precise vec4 delta=(float(i&m)*x-float(j&m)*y)*(1./32.);
            precise vec2 old=.5*(ledge(q+delta)+ledge(q-delta));
            xy=mix(xy,old,smoothstep(.72,1.,r));
        }
    }
    gl_ClipDistance[0]=q.z-limits.y-(limits.y>0.?.22:0.);
    gl_Position=project(lens,vec3(xy,q.z-grid.eye.z-dropAt(xy)));
}
