#version 460
#extension GL_GOOGLE_include_directive : require
#include "understorey.glsl"
#include "leaf_area.glsl"
layout(std430,binding=2) readonly buffer Library {uvec4 vertices[];};
layout(location=0) flat out vec4 geometry;
layout(location=1) out vec2 local;

void main(){
    uint k=uint(gl_VertexIndex);
    uint kind=k/30u;
    Batch range=batches[kind];
    Colony plant=colonies[colonyRow(range,gl_InstanceIndex)];
    uint first=range.firstVertex+range.step*(1u+plant.attributes.w)-5u;
    uvec4 item=vertices[first+(k/6u)%5u];
    vec4 normal=unpackSnorm4x8(plant.attributes.y);
    mat3 pose=growthFrame(kind,unpackSnorm2x16(plant.attributes.x),normal.xy);
    vec2 h=unpackSnorm2x16(item.y);
    float scale=plant.root.w;
    vec3 centre=pose*vec3(unpackSnorm2x16(item.x),h.x)*scale;
    // The local tangent plane gives the horizontal intersection of
    // the lobe's closest point and the receiving patch.
    vec3 n=vec3(normal.xy,sqrt(max(.05,1.-dot(normal.xy,normal.xy))));
    float height=max(.008,dot(n,centre));
    vec2 origin=plant.root.xy+centre.xy-height*n.xy;
    float width2=height*height+h.y*h.y*scale*scale+.00025;
    float radius=3.0*sqrt(width2);
    vec2 side=vec2(1.);
    uint i=k%6u;
    if(i==0u||i==2u||i==3u)side.x=-1.;
    if(i==0u||i==1u||i==4u)side.y=-1.;
    local=side*radius;
    gl_Position=vec4(groundNdc(origin+local),.5,1.);
    float area=uintBitsToFloat(item.z)*scale*scale;
    geometry=vec4(-n.xy/n.z,width2,.25*area*sqrt(width2)/3.14159265);
}
