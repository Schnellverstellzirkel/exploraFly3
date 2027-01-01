#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "bearing.glsl"
#include "branches.glsl"
#include "branch_access.glsl"
layout(binding=3) uniform sampler2D ground;
layout(binding=4,std430) readonly buffer Plates { uvec4 roots[]; };
layout(binding=8,std430) readonly buffer Wood { uvec4 vertices[]; };
layout(location=0) out vec4 details;
layout(location=1) out vec3 grain;
layout(location=2) out vec3 surface;

void main(){
    uvec2 entry=groups[gl_InstanceIndex];
    Stem t=rootAt(entry.x&0x7fffffu,entry.y);
    uint forms=uint(pixel.w);
    uint form=(t.seed>>17)%forms;
    uvec4 item=roots[uint(gl_VertexIndex)+form*(roots.length()/forms)];
    uvec2 joint=groups[gl_InstanceIndex+uint(pixel.x)];
    BranchVertex v=unpackBranch(vertices[joint.x+(item.w&65535u)]);
    float dz=float(bitfieldExtract(int(joint.y),0,16))*(1./256.);
    t.base.z+=dz;
    vec2 h=unpackSnorm2x16(item.y);
    vec3 n=unpackSnorm4x8(item.z).xyz;
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    float size=stemRadius(t.extent,t.seed);
    vec2 limb=yaw*(16.*size*unpackSnorm2x16(item.x));
    // Keep every triangle within the soft ground disk around the stem.
    float room=float(entry.x>>23)*.01;
    float run=length(limb);
    float into=run/room;
    float scale=inversesqrt(sqrt(1.+into*into*into*into));
    limb*=scale;
    vec2 xy=t.base.xy+limb;
    vec3 bed=bearingPlane(ground,grid,xy);
    float rise=h.x*9.;
    float amount=1.-smoothstep(.66,1.,float(entry.y>>22)/1023.);
    float organic=.07+.15*float((t.seed>>4)&31u)/31.;
    float depth=organic+smoothstep(.68,1.22,into)*1.02;
    float height=rise-depth;
    vec3 offset=v.point*vec3(t.extent,t.extent,t.height);
    offset.xy=yaw*offset.xy;
    v.normal.xy=yaw*v.normal.xy;
    surface=normalize(v.normal);
    details=trunkTransfer(v,t.kind,branchSun(v,branchRay(sun.xyz,t.kind,t.extent,t.height)));
    float resolved=branchWeight(t.base+offset);
    details.x=mix(details.x,1.,resolved);
    float ring=float(item.w>>16);
    gl_ClipDistance[0]=1.;
    if(ring>0.){
        // Grow down from the real collar, then follow the local terrain.
        float free=smoothstep(1.,4.,ring);
        float lift=mix(rise*(.07555556/7.2)*t.height,bed.x-grid.eye.z-t.base.z+size*height,free);
        if(amount>0.){
            offset=mix(offset,vec3(limb,lift),amount);
            n=normalize(vec3(yaw*n.xy-n.z*bed.yz*free,n.z));
            surface=mix(surface,n,amount);
            float light=smoothstep(-.035,.74,height);
            float occlusion=mix(h.y,1.,smoothstep(1.25,2.65,rise))*(.33+.67*light);
            details.xyw=mix(details.xyw,vec3(vec2(mix(.33,1.,resolved),.56)*occlusion,0.),amount);
            gl_ClipDistance[0]=mix(1.,height+.055,amount);
        }
    }
    details.xy*=stemBark(t.kind,size,details.w);
    vec3 relative=t.base+offset;
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
    grain=barkFrame(offset+vec3(0,0,dz),t.seed);
}
