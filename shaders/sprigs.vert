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

// Angular distance to the outside of the local tuft. The mean side
// intercept through a circular shoot is pi/2 radii. Use the measured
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
    mat3 m=mat3(s.x.xyz,s.y.xyz,s.z.xyz);
    // At birth the shoot lies exactly on the plane used to build its
    // coverage map. Restore its third dimension as features resolve.
    local.z*=s.o.w;
    vec4 hinge=unpackSnorm4x8(s.parent.w);
    // A two-triangle parent folds across its diagonal. The longer
    // four-triangle strip folds at its middle row instead.
    float crease=hinge.w>0.? 2.*abs(local.y-.5+.5*local.x/hinge.w)-1.
                          : 1.-2.*abs(local.y-.5);
    kind=id/2u;
    // Straighten the diagonal fold as the branching conifer stem emerges.
    if(kind!=2u)crease*=1.-s.o.w;
    vec3 point=s.o.xyz+m*local+(crease/6.)*hinge.xyz;
    details=vec4(p.w,value.x,n.w*(1./.59),value.y);
    visibility=vec4(s.o.w,s.x.w,s.y.w,s.z.w);
    if(kind!=2u&&n.w>0.){
        // The socket sets the positions of insertion, even on a small
        // tree. Restore the physical length of each needle from its own
        // insertion as its volume resolves.
        mat3 scale=mat3(m[0]/.24,m[1]/.4,m[2]/.24);
        float run=.08*value.x;
        vec3 axis=scale*n.xyz;
        point+=s.o.w*run*(normalize(axis)-axis);
        // Rasterize the two tangents to a tapered strand. Its transverse
        // extent starts at the projection of the width used in the mask.
        vec3 flank=cross(axis,-point);
        flank*=inversesqrt(max(1.e-16,dot(flank,flank)));
        vec2 side=vec2(n.y,-n.x);
        side*=inversesqrt(max(1.e-8,dot(side,side)));
        float span=abs(dot(flank,m[0]*(side.x/.24)+m[1]*(side.y/.4)));
        point+=.001*p.w*mix(span,1.,s.o.w)*flank;
        worldNormal=cross(flank,normalize(axis))+1.29*sign(p.w)*flank;
        visibility.zw*=tuftAccess(value.yz,scale,run,kind==1u);
        details.x=sign(p.w);
        details.w=0.;
    }else{
        // Carry the leaf or twig normal through non-uniform crown scaling.
        worldNormal=normalize(mat3(cross(m[1],m[2]),cross(m[2],m[0]),cross(m[0],m[1]))*
                            (n.xyz*vec3(1.,.6,1.)));
    }
    gl_Position=project(lens,point);
    toEye=-point;
    boundary=s.parent.xyz;
}
