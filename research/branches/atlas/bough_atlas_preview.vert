#version 460
#extension GL_GOOGLE_include_directive : require
#define BOUGH_ATLAS_VERTEX
#include "bough_atlas.glsl"
#include "branches.glsl"
#include "botanics.glsl"
#include "stem.glsl"
struct Tree { vec4 base; vec4 shape; };
layout(std430,binding=0) readonly buffer Mesh { uvec4 vertices[]; };
layout(std430,binding=1) readonly buffer Grove { Tree trees[]; };
layout(push_constant) uniform View { vec4 right,up,forward,eye,sun,config; };
layout(location=5) out vec3 bright;
layout(location=6) out vec3 details;
void main(){
    Tree t=trees[gl_InstanceIndex];
    uint s=uint(t.shape.w), seed=floatBitsToUint(t.shape.z);
    float height=t.base.w,r=t.shape.x;
    vec3 base=t.base.xyz-eye.xyz;
    vec3 center=base+vec3(0.,0.,.5*height);
    vec3 V=eye.w>0.?-center:-forward.xyz*4096.;
    vec3 boughPosition;
    if(config.x<.5) {
        BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
        float angle=float((seed>>16)&2047u)*(boughTau/2048.);
        vec2 axis=vec2(cos(angle),sin(angle));
        mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
        v.normal.xy=yaw*v.normal.xy;
        boughPosition=base+vec3(yaw*v.point.xy*r,v.point.z*height);
        details=vec3(v.uv,v.tint);
        float beam=branchSun(v,branchRay(sun.xyz,s,r,height));
        vec3 n=normalize(v.normal);
        vec3 direct=vec3(1.95,1.9,1.8),ambient=vec3(.375,.445,.55);
        if(v.tint<0.) {
            vec3 bark=branchBark(int(s),v.point.z,v.tint);
            if(v.tint<-.5)bark*=stemBark(s,stemRadius(r,seed),v.point.z);
            bright=bark*(direct*(beam*max(0.,dot(sun.xyz,n)))+ambient*v.sky*(.54+.43*n.z));
        }else{
            Botanical b=botanicsBranch(n,normalize(V),sun.xyz,s,v.sky,beam,v.slope);
            bright=direct*b.beam+ambient*b.sky;
        }
    }else if(config.x==4.) {
        vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
        float reach=s==0u?.425:s==1u?.302:.35;
        vec3 axis=vec3(r,r,height*reach);
        vec3 c=base+vec3(0.,0.,height-axis.z);
        vec3 e=eye.w>0.?-c/axis:V/axis;
        vec3 v=normalize(e);
        vec3 u=normalize(cross(v,abs(v.z)>.99999?vec3(0.,1.,0.):vec3(0.,0.,1.)));
        vec3 w=cross(u,v);
        boughCrown=vec4((corner.x*u+corner.y*w)*inversesqrt(1.-1./dot(e,e)),1.);
        boughEye=vec4(e,0.);
        boughPack=uvec4(s,0u,0u,packHalf2x16(axis.xz));
        boughPosition=c+boughCrown.xyz*axis;
    }else{
        vec2 corner=vec2(gl_VertexIndex&1,(gl_VertexIndex>>1)&1)*2.-1.;
        float pixels=eye.w>0.?r*config.y/length(V):r*config.y;
        if(config.x==2.)pixels=20.;
        if(config.x==3.)pixels=1.;
        boughPosition=boughProject(base,r,height,s,seed,corner,V,pixels,1./1080.);
    }
    vec3 p=vec3(dot(boughPosition,right.xyz),-dot(boughPosition,up.xyz),dot(boughPosition,forward.xyz));
    gl_Position=vec4(p.x/right.w,p.y/up.w,.5-p.z/48.,1.);
    if(eye.w>0.)gl_Position.zw=vec2(.1,p.z);
}
