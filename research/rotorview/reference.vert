#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#define CAST_ONLY
#include "caster.glsl"
struct Vertex {vec4 point;vec4 normal;vec4 param;};
layout(std430,binding=1) readonly buffer Mesh {Vertex vertices[];};
layout(location=0) out vec3 localPos;
layout(location=1) flat out int row;
layout(location=2) out vec3 normal;
layout(location=3) flat out float diagnostic;
void main(){
    Vertex v=vertices[gl_VertexIndex];
    row=int(v.param.z);
    float a=row==0?0.:(row==1?craft.rotors.x:craft.rotors.y);
    float c=cos(a),s=sin(a);
    localPos=v.point.xyz;
    localPos.xz=mat2(c,-s,s,c)*localPos.xz;
    normal=v.normal.xyz;
    normal.xz=mat2(c,-s,s,c)*normal.xz;
    diagnostic=craft.controls.w;
    vec3 position=bodyAxes()*localPos+craft.origin.xyz;
    if(craft.engine.w>.5) {
        vec3 s=lightSpace(position);
        vec2 hub=lightSpace(craft.origin.xyz+craft.forward.xyz*craft.instruments.x).xy;
        bool testPlane=craft.engine.w>1.5&&craft.engine.w<2.5;
        vec2 uv=testPlane?(s.xy-hub)/(lightX.w*craft.instruments.y):s.xy-.5;
        gl_Position=vec4(uv*2.,s.z,1.);
    }else gl_Position=project(lens,position);
    gl_Position.xy+=craft.controls.xy*gl_Position.w;
}
