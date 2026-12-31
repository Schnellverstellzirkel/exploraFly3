#define GROW_SPRIGS
#define FOREST_VERTEX
#include "forest.glsl"
#include "branches.glsl"
#include "sprigs.glsl"
#include "botanics.glsl"

layout(local_size_x=64) in;
layout(binding=8,std430) readonly buffer Wood { uvec4 vertices[]; };

#ifdef EMIT_SPRIGS
shared float cut;
void budget(){
    // Saturation never picks an arbitrary arriving invocation. Set a
    // continuous threshold in projected leaf size, identical for every
    // tree. Drop the whole boundary bin when it cannot fit, then morph
    // in the first admitted bins. This bounds both indices and storage.
    if(gl_LocalInvocationIndex==0u){
        uint sum=0u;
        cut=0.;
        for(int i=127;i>=0;i--){
            uint n=terminal.cost[i];
            if(sum+n>tipCap){
                cut=float(i+1)+float(sum+n-tipCap)/float(n);
                break;
            }
            sum+=n;
        }
    }
    barrier();
}
#endif

void main(){
#ifdef EMIT_SPRIGS
    budget();
    uint index=gl_GlobalInvocationID.x;
    if(index>=terminal.live)return;
    uint address=terminal.candidates[index];
    uint slot=seatOf(address/socketCap);
    uvec2 span=groups[slot+1];
    uint i=address%socketCap;
    float rank=uintBitsToFloat(terminal.detail[address]);
    float fraction=smoothstep(cut,cut+14.,rank);
    terminal.detail[address]=floatBitsToUint(fraction);
    if(fraction<=0.)return;
#else
    uint tree=gl_WorkGroupID.y;
    uint slot=seatOf(tree);
    uvec2 span=groups[slot+1];
    uint i=gl_GlobalInvocationID.x;
    if(i>=span.y)return;
    uint address=tree*socketCap+i;
    terminal.detail[address]=0u;
#endif
    uint link=links[span.x+i];
    uint j=link&0xffffffu;
    uint last=j+(link>>24)-2u;
    BranchVertex a=unpackBranch(vertices[j]),b=unpackBranch(vertices[j+1u]);
    BranchVertex c=unpackBranch(vertices[last]),d=unpackBranch(vertices[last+1u]);
    vec3 base=.5*(a.point+b.point);
    vec3 axis=.5*(c.point+d.point)-base;
    vec3 side=(b.point-a.point+d.point-c.point)*
               ((224./1024.)/(b.uv.x-a.uv.x+d.uv.x-c.uv.x));
    uvec2 entry=groups[slot];
    Stem t=rootAt(entry.x&0x7fffffu,entry.y);
    uint dz=(entry.x>>23)|((entry.y>>22)<<9);
    t.base.z+=float(bitfieldExtract(int(dz),0,16))*(1./256.);
    vec3 scale=vec3(t.extent,t.extent,t.height);
    float angle=float((t.seed>>16)&2047u)*(6.28318530718/2048.);
    vec2 h=vec2(cos(angle),sin(angle));
    mat2 yaw=mat2(h,vec2(-h.y,h.x));
    vec3 fold;
    float halfWidth=0.;
    if(last==j+2u){
        fold=.25*(a.point-b.point-c.point+d.point);
        halfWidth=(b.uv.x-a.uv.x)*(512./224.);
    }else{
        vec3 mid=.5*(unpackBranch(vertices[j+2u]).point+unpackBranch(vertices[j+3u]).point);
        fold=mid-base-.5*axis;
    }
    fold*=scale;
    fold.xy=yaw*fold.xy;
    base*=scale;
    axis*=scale;
    side*=scale;
    base.xy=yaw*base.xy;
    axis.xy=yaw*axis.xy;
    side.xy=yaw*side.xy;
    base+=t.base;
    base.z-=dropAt(base.xy);
    uint id=t.kind*2u+uint(a.uv.x>=.25);
    vec3 normal=cross(side,axis);
    float area=length(normal);
#ifndef EMIT_SPRIGS
    if(area<=1.e-9||terminal.draws[id].indices==0u)return;
    vec3 p=base+.5*axis;
    vec4 clip=project(lens,p);
    float bound=.57*length(axis)+.65*length(side)+.3*sqrt(area);
    if(clip.w+bound<lens.forward.w ||
       any(greaterThan(abs(clip.xy),vec2(clip.w+bound*1.1)+bound/vec2(lens.right.w,lens.up.w))))return;
    // At nominal scale the gate corresponds to a 40 mm birch blade,
    // a spruce needle or a short section of a pine fascicle. Past this
    // distance the same filaments survive as a filtered projection.
    float l=sqrt(area)*(t.kind==2u?.13:t.kind==1u?.047:.038);
    float footprint=l/(pixel.z*max(.015,clip.w));
    if(footprint<=5.)return;
    float rank=min(127.99,13.*log2(footprint*.2));
    uint bin=uint(rank);
    uint weight=(terminal.draws[id].indices+1535u)/1536u;
    // At most one entry per reserved socket. Build the next dispatch in
    // this pass so its size follows visible work, even at maximum zoom.
    uint dest=atomicAdd(terminal.live,1u);
    terminal.candidates[dest]=address;
    if((dest&63u)==0u)atomicAdd(terminal.groupsX,1u);
    atomicAdd(terminal.cost[bin],weight);
    terminal.detail[address]=floatBitsToUint(rank);
#else
    vec3 depth=normal*sqrt(.6/area);
    float access=.25*(a.sky+b.sky+c.sky+d.sky);
    vec3 ray=branchRay(sun.xyz,t.kind,t.extent,t.height);
    ray.xy=transpose(yaw)*ray.xy;
    float lit=.25*(branchSun(a,ray)+branchSun(b,ray)+branchSun(c,ray)+branchSun(d,ray));
    // The parent stores a transfer from sunlight and skylight to
    // outgoing radiance. Carry that boundary condition into the first
    // resolved leaves; transfer the angular detail with their volume.
    vec3 n=normalize(a.normal+b.normal+c.normal+d.normal);
    n.xy=yaw*n.xy;
    Botanical previous=botanicsBranch(n,normalize(-base-axis*.5),sun.xyz,t.kind,
                                     access,lit,.25*(a.slope+b.slope+c.slope+d.slope));
    uvec4 parent=uvec4(packHalf2x16(previous.beam.rg),packHalf2x16(previous.sky.rg),
                       packHalf2x16(vec2(previous.beam.b,previous.sky.b)),packSnorm4x8(vec4(6.*fold,halfWidth)));
    uint k=atomicAdd(terminal.draws[id].count,1u);
    terminal.shoots[id*tipCap+k]=Shoot(vec4(base,fraction),vec4(side,.5*(a.tint+d.tint)),
                                         vec4(axis,access),vec4(depth,lit),parent);
#endif
}
