#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "lettering.glsl"
layout(location=0) in vec3 localPos;
layout(location=1) in vec3 relative;
layout(location=2) in vec3 normal;
layout(location=3) in vec4 details;
layout(location=4) flat in int material;
layout(location=0) out vec4 color;

// Geometry inspection. This isolated light does not replace the game materials.
void main(){
    vec3 n=normalize(normal),v=normalize(-relative);
    vec3 l=normalize(vec3(-.2,-.8,1.));
    vec3 d=normalize(l+v);
    vec2 p=(details.xy-.5)*vec2(8.9,14.);
    vec2 width=fwidth(p);
    float base=.042;
    if(material==STEEL||material==SCREWS)base=.33;
    if(material==SEAT_FRAME)base=.096;
    if(material==PANEL||material==DARK)base=.017;
    if(material==ROCKER)base=.023;
    if(material==LEATHER)base=.072;
    if(round(details.w)==4.)base=.74;
    if(round(details.w)==7.)base=.23;
    if(material==PLACARD){
        float ink=letter(uint(details.w),p,max(width.x,width.y),.72);
        base=mix(.042,.8,ink);
    }
    float spec=pow(max(0.,dot(n,d)),48.);
    float a=base*(.26+.66*max(dot(n,l),0.)+.2*n.z)+spec*.32;
    color=vec4(vec3(sqrt(max(0.,a*details.z))),1.);
}
