#version 460
#extension GL_GOOGLE_include_directive : require
#include "understorey.glsl"
layout(std430,binding=2) readonly buffer Library {uvec4 vertices[];};
layout(location=0) out vec3 beam;
layout(location=2) out vec2 leaf;
layout(location=1) out vec3 diffuse;

void main(){
    uint kind=uint(gl_VertexIndex)>>16;
    Batch range=batches[kind];
    Colony plant=colonies[range.start+gl_InstanceIndex];
    uint address=range.firstVertex+range.step*plant.attributes.w+(uint(gl_VertexIndex)&65535u);
    uvec4 item=vertices[address];
    leaf=unpackUnorm4x8(item.y).zw*vec2(2.,1.)-vec2(1.,0.);
    vec2 h=unpackSnorm2x16(item.y);
    vec3 p=vec3(unpackSnorm2x16(item.x),h.x);
    h.y=max(0.,p.z+.2*length(p.xy));
    vec4 g=unpackUnorm4x8(item.z);
    vec3 n=g.xyz*2.-1.;
    vec4 color=unpackUnorm4x8(item.w);
    vec2 axis=unpackSnorm2x16(plant.attributes.x);
    mat2 yaw=mat2(axis,vec2(-axis.y,axis.x));
    vec4 flex=unpackSnorm4x8(plant.attributes.y);
    vec4 lighting=unpackUnorm4x8(plant.attributes.z);
    // Rotate from vertical into the growth direction. The trunk tends
    // upright while low herbs lie more nearly parallel to a steep bank.
    vec3 pole=vec3(flex.xy,sqrt(max(.0,1.-dot(flex.xy,flex.xy))));
    pole=normalize(mix(vec3(0,0,1),pole,kind==0u?.47:.79));
    mat3 pose=mat3(vec3(1.,0.,-pole.x),vec3(0.,1.,-pole.y),pole);
    vec2 a=pole.xy/(1.+pole.z);
    pose[0].xy-=pole.x*a;
    pose[1].xy-=pole.y*a;
    p.xy=yaw*p.xy;
    n.xy=yaw*n.xy;
    p=pose*p;
    n=pose*n;
    p.xy+=flex.zw*(min(.11,.47*h.y)*h.y);
    vec3 q=plant.root.xyz+p*plant.root.w;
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
