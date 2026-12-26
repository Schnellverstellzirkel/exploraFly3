#version 460
#extension GL_GOOGLE_include_directive : require
#define PLOTS_VERTEX
#include "plots_frame.glsl"

layout(binding=2,std430) readonly buffer FarmMesh { uvec4 corners[]; };
layout(location=0) out vec3 relative;
layout(location=1) out vec3 local;
layout(location=2) out vec3 normal;
layout(location=3) flat out uvec2 info;
layout(location=4) flat out vec4 dimensions;
void main(){
    Farm f=item[gl_InstanceIndex];
    uvec4 v=corners[gl_VertexIndex];
    uint id=uint(f.origin.w);
    uint shape=id&3u;
    uint mat=v.w>>24u;
    info=uvec2(id,mat);
    dimensions=f.axis;
    vec3 p=uintBitsToFloat(v.xyz);
    vec3 n=unpackSnorm4x8(v.w).xyz;
    mat2 axes=farmAxes(f.axis.xy);
    if(shape==POST){
        if(mat==WOOD||mat==ENDGRAIN){
            p.xy*=25.*f.axis.z;
            if(p.z>1.)p.z+=f.axis.w-1.18;
        }else p.y+=f.axis.z;
    }else if(shape==GATE){
        if(mat==HINGE)axes=farmAxes(f.link.xy);
        p.x*=f.axis.z/4.22;
    }else if(shape==BALE){
        // The entire lower rim rests on the local four-point support
        // plane. Slight compression and uneven wrapping vary by roll.
        vec2 h=seedOf(id);
        float shoulder=sin(dot(p.xy,vec2(4.,2.))+6.28*h.x);
        float buckle=cos(8.*p.y+4.*h.y+1.9*p.z)*sin(9.*p.x-3.*h.x);
        p.xy*=f.axis.z*(1.+.008*shoulder+.006*buckle);
        p.z=p.z*f.axis.w+.007*(shoulder+buckle)*smoothstep(.76,1.,p.z);
        n.xy-=f.link.xy*n.z;
    }
    if(shape==BRACE){
        vec3 u=vec3(axes[1],0.), t=normalize(f.link.xyz);
        mat3 basis=mat3(u,cross(t,u),t);
        local=vec3(p.xy,p.z*length(f.link.xyz));
        normal=basis*n;
        relative=f.origin.xyz+basis*local;
    }else{
        local=p;
        normal=vec3(axes*n.xy,n.z);
        if(shape==BALE)p.z+=dot(p.xy,f.link.xy);
        relative=f.origin.xyz+vec3(axes*p.xy,p.z);
    }
    gl_ClipDistance[0]=grid.eye.z+relative.z;
    relative.z-=dropAt(relative.xy);
    gl_Position=project(lens,relative);
}
