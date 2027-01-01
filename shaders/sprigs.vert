#version 460
#extension GL_GOOGLE_include_directive : require
#include "forest.glsl"
#include "sprigs.glsl"

layout(binding=8,std430) readonly buffer Tips {uvec4 tips[];};
layout(location=0) out vec3 worldNormal;
layout(location=1) out vec3 toEye;
layout(location=2) out vec4 details;
layout(location=3) out vec4 visibility;
layout(location=4) flat out uint kind;
layout(location=5) flat out uvec3 boundary;
layout(location=6) out vec2 variation;
layout(location=7) flat out vec3 leafGain;

// Angular distance to the outside of the local tuft. The mean chord
// across a circular shoot is pi/2 radii. Use the measured
// open fraction to approximate the radial optical depth for each species.
vec2 tuftAccess(vec2 oct,mat3 scale,float run,bool pine){
    vec3 outwards=vec3(oct,1.-dot(abs(oct),vec2(1.)));
    outwards.xy-=clamp(-outwards.z,0.,1.)*sign(oct);
    vec3 normal=normalize(scale*outwards);
    float tau=pine?.501:.693;
    float r=clamp(run*(pine?1./.05112:1./.01176),0.,1.);
    float u=r*dot(normal,sun.xyz);
    float chord=sqrt(max(0.,1.-r*r+u*u))-u;
    return vec2(mix(exp(-tau),.8,r*r),exp(-tau*chord));
}

void main(){
    uvec4 v=tips[gl_VertexIndex];
    uint id=v.w>>24;
    Shoot s=terminal.shoots[id*tipCap+gl_InstanceIndex];
    vec4 p=vec4(unpackSnorm2x16(v.x),unpackSnorm2x16(v.y));
    vec4 n=unpackSnorm4x8(v.z);
    vec4 value=unpackSnorm4x8(v.w);
    vec3 local=p.xyz*vec3(1./1.6,1./.97,.5);
    float lift=smoothstep(strandStep,strandStep+14.,s.origin.w);
    vec3 width=vec3(0.);
    if(id<4u&&n.w>0.){
        vec2 strand=unpackSnorm4x8(v.y).zw;
        p.w=strand.x;
        local.z-=(1.-lift)*strand.y*(id<2u?.1:.4);
        vec2 side=vec2(n.y,-n.x);
        width.xy=side*inversesqrt(max(1.e-12,dot(side,side)));
    }else if(id>=6u&&n.w>0.){
        local.z-=(1.-smoothstep(sectionStep,strandStep,s.origin.w))*.25*value.z;
    }
    mat3 m=mat3(s.side,s.axis,s.depth);
    // At birth the shoot lies exactly on the plane used to build its
    // coverage map. Restore its third dimension as features resolve.
    float volume=smoothstep(0.,14.,s.origin.w);
    local.z*=volume;
    vec4 hinge=unpackSnorm4x8(s.parent.w);
    // The two-triangle parent folds diagonally. Longer strips fold
    // along the conifer spine or at the middle row of a birch twig.
    float crease=hinge.w>0.? 2.*abs(local.y-.5+.5*local.x/hinge.w)-1.
                : hinge.w<0.? abs(local.x/hinge.w)
                          : 1.-2.*abs(local.y-.5);
    kind=(id>=6u?(id-6u)%4u:id)/2u;
    // Straighten the parent fold as the branching conifer stem emerges.
    if(kind!=2u)crease*=1.-volume;
    vec3 point=s.origin.xyz+m*local+(crease/6.)*hinge.xyz;
    details=vec4(p.w,value.x,n.w*(1./.59),value.y);
    // Individual tuft tangents resolve before the full depth of the
    // sprig. Let their angular response lead the geometric transition.
    vec4 tint=unpackUnorm4x8(s.tint);
    leafGain=tint.rgb/stemScale;
    visibility=vec4(id>=6u?sqrt(volume):volume,tint.a,unpackHalf2x16(s.access));
    variation=vec2(1.);
    if(kind!=2u){
        visibility.y*=(.86+.24*local.y)/.98;
        vec4 slopes=unpackSnorm4x8(s.gradients);
        vec2 q=2.*local.xy-vec2(0.,1.);
        variation=max(vec2(0.),1.+vec2(dot(slopes.xy,q),dot(slopes.zw,q)));
    }
    if(id>=6u&&n.w>0.){
        // The coverage map stores tangent directions in template space.
        // Transform eye and sun once per corner for the angular response.
        vec3 axis=normalize(n.xyz);
        vec3 u=normalize(vec3(axis.y,-axis.x,0.));
        mat3 basis=transpose(mat3(normalize(m[0]),normalize(m[1]),normalize(m[2]))*
                             mat3(u,cross(axis,u),axis));
        worldNormal=basis*sun.xyz;
        toEye=basis*(-point);
        details.xy=vec2(p.w,unpackSnorm2x16(v.w).x);
        details.w=0.;
        kind+=3u;
        gl_Position=project(lens,point);
        boundary=s.parent.xyz;
        return;
    }else if(kind!=2u&&n.w>0.){
        // The socket sets the positions of insertion, even on a small
        // tree. Restore the physical length of each needle from its own
        // insertion as its volume resolves.
        mat3 scale=mat3(m[0]/.24,m[1]/.4,m[2]/.24);
        float run=.08*value.x;
        vec3 axis=scale*n.xyz;
        vec3 dir=normalize(axis);
        point+=lift*run*(dir-axis);
        // Rasterize the two tangents to a tapered strand. Its transverse
        // extent starts at the projection of the width used in the mask.
        vec3 flank=cross(axis,-point);
        flank*=inversesqrt(max(1.e-16,dot(flank,flank)));
        vec3 projected=scale*width;
        float side=dot(projected,flank)<0.?-1.:1.;
        point+=.001*p.w*mix(projected,side*flank,lift);
        worldNormal=cross(flank,dir)+lift*1.29*sign(p.w)*side*flank;
        visibility.zw*=mix(vec2(.65,.63),tuftAccess(value.yz,scale,run,kind==1u),lift);
        details.x=sign(p.w);
        details.w=0.;
    }else{
        if(kind<2u)visibility.zw*=kind==0u?.50:.61;
        // Carry the leaf or twig normal through non-uniform crown scaling.
        worldNormal=normalize(mat3(cross(m[1],m[2]),cross(m[2],m[0]),cross(m[0],m[1]))*
                            (n.xyz*vec3(1.,.6,1.)));
    }
    gl_Position=project(lens,point);
    toEye=-point;
    boundary=s.parent.xyz;
}
