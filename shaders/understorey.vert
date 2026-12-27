#version 460
#extension GL_GOOGLE_include_directive : require
#include "understorey.glsl"
#include "plant_geometry.glsl"
layout(location=0) out vec3 beam;
layout(location=2) out vec2 leaf;
layout(location=1) out vec3 diffuse;

void main(){
    uvec4 item;
    vec4 lighting;
    mat3 pose;
    vec3 q=plantPoint(item,lighting,pose);
    leaf=unpackUnorm4x8(item.y).zw*vec2(2.,1.)-vec2(1.,0.);
    vec4 g=unpackUnorm4x8(item.z);
    vec3 n=pose*(g.xyz*2.-1.);
    vec4 color=unpackUnorm4x8(item.w);
    gl_Position=project(lens,q);
    float nl=dot(sun.xyz,n);
    float directLight=max(0.,nl)+.68*color.a*max(0.,-nl);
    float growth=.73+.52*lighting.w;
    vec3 rho=color.rgb*(growth/3.)*mix(vec3(.84,.94,.98),vec3(1.34,1.,.79),lighting.z);
    // The top cuticle reflects a broad highlight. On the lower face
    // transmission is diffuse. Guard exact backlighting.
    vec3 halfVector=sun.xyz-q*inversesqrt(max(.002,dot(q,q)));
    halfVector*=inversesqrt(max(1.e-6,dot(halfVector,halfVector)));
    float nh=max(0.,dot(n,halfVector));
    float lobe=1.-.84*nh*nh;
    float glint=.0028*color.a*max(0.,nl)/(lobe*lobe);
    beam=(rho*directLight+glint)*(lighting.x*g.w);
    diffuse=rho*(lighting.y*g.w*(.54+.34*n.z+.17*color.a));
}
