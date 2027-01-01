#define GROW_SPRIGS
#define FOREST_VERTEX
#include "forest.glsl"
#include "branches.glsl"
#include "branch_access.glsl"
#include "sprigs.glsl"
#include "botanics.glsl"

layout(local_size_x=64) in;
layout(binding=8,std430) readonly buffer Wood { uvec4 vertices[]; };

// Birch blades have no intermediate geometry. Reserve their share
// between the first two conifer levels, retaining the original gate.
const float birchBias=8.;

// One charge per 256 triangles, rounded up even for the smallest shoot.
const uint blockIndices=3u*524288u/tipCap;
uint costOf(uint id){return (terminal.draws[id].indices+blockIndices-1u)/blockIndices;}

// Keep the budget steady as many shoots move through a bin together.
// Split the charge upward only. Every admitted shoot is fully counted
// above the discarded boundary bin, including at the finest level.
const uint units=32u;
void charge(float rank,uint cost){
    uint i=uint(rank);
    uint total=units*cost;
    uint upper=i==127u?0u:uint(round(fract(rank)*float(total)));
    atomicAdd(terminal.cost[i],total-upper);
    if(upper>0u)atomicAdd(terminal.cost[i+1u],upper);
}

#ifdef EMIT_SPRIGS
Botanical corner(BranchVertex v,vec3 V,vec3 ray,mat2 yaw,uint species,float resolved){
    vec3 n=normalize(v.normal);
    n.xy=yaw*n.xy;
    return botanicsBranch(n,V,sun.xyz,species,v.sky,mix(branchSun(v,ray),1.,resolved),v.slope);
}
vec2 slopes(vec4 x){
    return vec2(x.y+x.w-x.x-x.z,x.z+x.w-x.x-x.y)/max(1.e-6,x.x+x.y+x.z+x.w);
}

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
            if(sum+n>tipCap*units){
                cut=float(i+1)+float(sum+n-tipCap*units)/float(n);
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
    float level=max(0.,rank-cut);
    terminal.detail[address]=floatBitsToUint(level);
    if(level<=0.)return;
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
    }else if(t.kind!=2u){
        // A conifer's inner pair follows the physical spine. Negative
        // half width selects a transverse crease in sprigs.vert.
        vec3 root=unpackBranch(vertices[j+2u]).point;
        fold=base-root;
        base=root;
        axis=unpackBranch(vertices[j+3u]).point-root;
        halfWidth=-(b.uv.x-a.uv.x)*(512./224.);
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
    // a lateral spruce shoot or a section of a pine fascicle.
    float l=sqrt(area)*.13;
    if(t.kind!=2u){
        vec2 outside=max(vec2(0.),abs(clip.xy)-clip.w)*vec2(lens.right.w,lens.up.w);
        float fraction=1.-smoothstep(0.,bound,length(outside));
        // Use the geometric mean of the socket and the physical tuft
        // scale. Large crown variants still give way to a closer tuft.
        // Sky visibility distinguishes an exposed tip from the same
        // support buried behind several overlapping courses of limbs.
        float access=.25*(a.sky+b.sky+c.sky+d.sky);
        float facing=abs(dot(normal,p))/max(1.e-10,area*length(p));
        float nominal=t.kind==0u?.045:.05112;
        l=min(.067,nominal*sqrt(sqrt(area)/.31)*(.51+access)*(.74+.56*facing))*fraction;
    }
    float footprint=l/(pixel.z*max(.015,clip.w));
    if(footprint<=5.)return;
    float rank=min(127.99,13.*log2(footprint*.2)+(t.kind==2u?birchBias:0.));
    uint weight=costOf(id);
    if(t.kind!=2u){
        // Charge the broad section first. Pay the additional cost of
        // the inclined pair (including overlapping pixels) and then
        // of the individual strands only at their finer thresholds.
        uint broad=costOf(id+10u);
        uint pair=min(weight,costOf(id+6u)+(t.kind==0u?4u:2u));
        if(rank>strandStep)charge(rank-strandStep,weight-pair);
        if(rank>sectionStep)charge(rank-sectionStep,pair-broad);
        weight=broad;
    }
    // At most one entry per reserved socket. Build the next dispatch in
    // this pass so its size follows visible work, even at maximum zoom.
    uint dest=atomicAdd(terminal.live,1u);
    terminal.candidates[dest]=address;
    if((dest&63u)==0u)atomicAdd(terminal.groupsX,1u);
    charge(rank,weight);
    terminal.detail[address]=floatBitsToUint(rank);
#else
    if(t.kind==2u)level=min(level,rank-birchBias);
    else if(level<=strandStep)id+=level<=sectionStep?10u:6u;
    vec3 depth=normal*sqrt(.6/area);
    float access=.25*(a.sky+b.sky+c.sky+d.sky);
    vec3 ray=branchRay(sun.xyz,t.kind,t.extent,t.height);
    ray.xy=transpose(yaw)*ray.xy;
    float lit=.25*(branchSun(a,ray)+branchSun(b,ray)+branchSun(c,ray)+branchSun(d,ray));
    float resolved=branchWeight(base+.5*axis);
    lit=mix(lit,1.,resolved);
    // The parent stores a transfer from sunlight and skylight to
    // outgoing radiance. Carry that boundary condition into the first
    // resolved leaves; transfer the angular detail with their volume.
    vec3 V=normalize(-base-axis*.5);
    Botanical previous;
    uint gradients=0u;
    if(t.kind==2u){
        vec3 n=normalize(a.normal+b.normal+c.normal+d.normal);
        n.xy=yaw*n.xy;
        previous=botanicsBranch(n,V,sun.xyz,t.kind,access,lit,.25*(a.slope+b.slope+c.slope+d.slope));
    }else{
        // Retain the directional gradients over the strip at birth.
        // Normalize in green, the strongest channel in all three species.
        Botanical u=corner(a,V,ray,yaw,t.kind,resolved),v=corner(b,V,ray,yaw,t.kind,resolved),
                  w=corner(c,V,ray,yaw,t.kind,resolved),x=corner(d,V,ray,yaw,t.kind,resolved);
        previous=Botanical(.25*(u.beam+v.beam+w.beam+x.beam),.25*(u.sky+v.sky+w.sky+x.sky));
        vec2 beam=slopes(vec4(u.beam.g,v.beam.g,w.beam.g,x.beam.g));
        vec2 sky=slopes(vec4(u.sky.g,v.sky.g,w.sky.g,x.sky.g));
        gradients=packSnorm4x8(vec4(beam,sky));
    }
    uvec4 parent=uvec4(packHalf2x16(previous.beam.rg),packHalf2x16(previous.sky.rg),
                       packHalf2x16(vec2(previous.beam.b,previous.sky.b)),packSnorm4x8(vec4(6.*fold,halfWidth)));
    uint k=atomicAdd(terminal.draws[id].count,1u);
    uint tint=packUnorm4x8(vec4(stemScale*stemGain(t.site,t.seed,t.kind),.5*(a.tint+d.tint)));
    terminal.shoots[id*tipCap+k]=Shoot(vec4(base,level),side,tint,
                                       axis,packHalf2x16(vec2(access,lit)),depth,gradients,parent);
#endif
}
