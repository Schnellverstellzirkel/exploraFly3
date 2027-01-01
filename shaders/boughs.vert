#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "branches.glsl"
#include "branch_access.glsl"
#include "sprigs.glsl"
#include "botanics.glsl"

layout(binding=8,std430) readonly buffer Wood { uvec4 vertices[]; };
layout(location=0) out vec4 details;
layout(location=2) out vec3 sunlightTerm;
layout(location=3) out vec3 domeTerm;
layout(location=4) flat out float treeFade;

void main() {
    uvec2 entry=groups[gl_InstanceIndex];
    uint packed=entry.x;
    bool micro=((entry.y>>29)&3u)==3u;
    if(micro)entry=groups[seatOf(packed)];
    Stem t=rootAt(entry.x&0x7fffffu,entry.y);
    uint lodLevel=(entry.y>>29)&3u;
    float d=length(t.base);
    float limit=forestLimit(t.seed);
    float l0End=limit*meshLod.x;
    float l1End=limit*meshLod.y;
    float l0Start=l0End*meshLod.z;
    float l1Start=l1End*meshLod.z;
    float fadeStart=forestFadeStart(limit);
    // Signed complementary cross-fade factor:
    //  0.0 = solid (skip dither), >0 = fading out (discard ign < fade),
    //  <0 = fading in (discard ign >= -fade).
    float fade=0.;
    if(lodLevel==0u) {
        if(d>l0Start)fade=max(1e-4,smoothstep(l0Start,l0End,d));
    } else if(lodLevel==1u) {
        if(d<l0End)fade=-max(1e-4,smoothstep(l0Start,l0End,d));
        else if(d>l1Start)fade=max(1e-4,smoothstep(l1Start,l1End,d));
    } else {
        if(d<l1End)fade=-max(1e-4,smoothstep(l1Start,l1End,d));
        else if(d>fadeStart)fade=max(1e-4,smoothstep(fadeStart,limit,d));
    }
    treeFade=fade;
    uint dz=(entry.x>>23)|((entry.y>>22)<<9);
    t.base.z+=float(bitfieldExtract(int(dz),0,16))*(1./256.);
    BranchVertex v=unpackBranch(vertices[gl_VertexIndex]);
    // The top ring of the root replaces both lower stem courses exactly.
    // Zero on the shared ring makes clipping interpolate to its vertices.
    gl_ClipDistance[0]=((entry.y&0x80000000u)!=0u&&v.tint<-.5&&v.point.z<.044)?-1.:0.;
    vec3 offset=v.point*vec3(t.extent,t.extent,t.height);
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    offset.xy=yaw*offset.xy;
    v.normal.xy=yaw*v.normal.xy;
    vec3 relative=t.base+offset;
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
    details=vec4(v.uv,v.tint,0.);
    if(micro&&v.tint>=0.){
        uint vtx=uint(gl_VertexIndex);
        uint code=(links[vtx>>1]>>((vtx&1u)*16u))&65535u;
        if(code!=0u&&terminal.detail[packed*socketCap+(code-1u)]!=0u)
            gl_ClipDistance[0]=-1.;
    }
    float beam=branchSun(v,branchRay(sun.xyz,t.kind,t.extent,t.height));
    float resolved=branchWeight(relative);
    vec3 n=normalize(v.normal);
    if(v.tint<-.5){
        sunlightTerm=barkFrame(offset+vec3(0,0,float(bitfieldExtract(int(dz),0,16))*(1./256.)),t.seed);
        domeTerm=n;
        details=trunkTransfer(v,t.kind,beam);
        details.x=mix(details.x,1.,resolved);
        details.xy*=stemBark(t.kind,stemRadius(t.extent,t.seed),details.w);
    }else if(v.tint<0.) {
        vec3 bark=branchBark(int(t.kind),v.point.z,v.tint);
        sunlightTerm=bark*(mix(beam,1.,resolved)*max(0.,dot(sun.xyz,n)));
        domeTerm=bark*(v.sky*(.54+.43*n.z));
    }else{
        Botanical b=botanicsBranch(n,normalize(-relative),sun.xyz,t.kind,v.sky,
                                     mix(beam,1.,resolved),v.slope);
        vec3 gain=stemGain(t.site,t.seed,t.kind);
        sunlightTerm=b.beam*gain;
        domeTerm=b.sky*gain;
    }
}
