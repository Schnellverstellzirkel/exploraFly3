#version 460
#extension GL_GOOGLE_include_directive : require
#define FOREST_VERTEX
#include "forest.glsl"
#include "bearing.glsl"
#include "branches.glsl"
layout(binding=3) uniform sampler2D ground;
layout(binding=4,std430) readonly buffer Plates { uvec4 roots[]; };
layout(location=0) out vec2 tex;
layout(location=1) out vec3 shade;
layout(location=2) out vec3 light;

void main(){
    uvec2 entry=groups[gl_InstanceIndex];
    Stem t=rootAt(entry.x&0x7fffffu,entry.y);
    uint forms=uint(pixel.w);
    uint form=(t.seed>>17)%forms;
    uvec4 item=roots[uint(gl_VertexIndex)+form*(roots.length()/forms)];
    vec2 h=unpackSnorm2x16(item.y);
    vec3 n=unpackSnorm4x8(item.z).xyz;
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 axis=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    float size=t.extent*(.052-.0032*float((t.seed>>12)&3u));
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
    float organic=.088+.198*float((t.seed>>4)&31u)/31.;
    float depth=organic+smoothstep(.63,1.14,into)*1.25;
    float height=rise-depth-(1.-amount)*(1.25+max(0.,rise));
    vec3 position=vec3(xy,bed.x+size*height-grid.eye.z-dropAt(xy));
    // A triangle spanning a crease can briefly daylight below its own
    // receiving facet. Leave only the buried seam allowance.
    gl_ClipDistance[0]=height+.055;
    gl_Position=project(lens,position);
    n=normalize(vec3(yaw*n.xy-n.z*bed.yz,n.z));
    vec3 bark=branchBark(int(t.kind),0.,-.8);
    vec3 wood=branchBark(int(t.kind),0.,-.4);
    vec3 albedo=mix(wood,bark,.27+.73*smoothstep(0.,2.8,rise));
    float occlusion=h.y*smoothstep(-.44,1.06,rise);
    light=albedo*(.14*occlusion*max(0.,dot(n,sun.xyz)));
    shade=albedo*(occlusion*(.32+.25*n.z));
    vec2 uv=unpackUnorm2x16(item.w);
    tex=(vec2(t.kind,3)+.0625+.875*uv)*.25;
}
