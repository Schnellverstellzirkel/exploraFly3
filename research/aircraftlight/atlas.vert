#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "cockpit_motion.glsl"
#include "aviator_motion.glsl"
#include "surfaces.glsl"
#define CAST_ONLY
#include "caster.glsl"
#ifdef COMPACT
layout(std430,binding=1) readonly buffer Mesh {vec4 vertices[];};
#else
struct Vertex {vec4 point;vec4 normal;vec4 param;};
layout(std430,binding=1) readonly buffer Mesh {Vertex vertices[];};
#endif
void main(){
#ifdef COMPACT
    vec4 source=vertices[gl_VertexIndex];
    vec3 p=source.xyz;
    float id=source.w;
#else
    Vertex v=vertices[gl_VertexIndex];
    vec3 p=v.point.xyz;
    float id=v.param.z;
#endif
    vec3 n=vec3(0.);
    int part=int(id);
    if(part==1||part==2){
        float a=part==1?craft.rotors.x:craft.rotors.y;
        float c=cos(a),s=sin(a);
        p.xz=mat2(c,-s,s,c)*p.xz;
    }
    if(part>=3&&part<=5)cockpitMotion(part,p,n);
    if(part>=6&&part<=9)pilotMotion(id,p,n);
    if(part>=10&&part<=18)surfaceMotion(part,p,n);
    vec3 s=lightSpace(bodyAxes()*p+craft.origin.xyz);
    gl_Position=vec4(2.*s.xy-1.,s.z,1.);
}
