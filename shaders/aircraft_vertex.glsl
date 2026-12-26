#include "wyvern.glsl"
#include "cockpit_motion.glsl"
#include "aviator_motion.glsl"
#include "surfaces.glsl"
#include "sweep.glsl"
#include "aircraftlight.glsl"
#define CAST_ONLY
#include "caster.glsl"
#ifdef REFLECTED_PASS
#include "rearview.glsl"
#endif
struct Vertex {vec4 point;vec4 normal;vec4 param;};
layout(std430,binding=1) readonly buffer Mesh {Vertex vertices[];};
layout(location=0) out vec3 localPos;
layout(location=1) out vec3 relative;
layout(location=2) out vec3 normal;
layout(location=3) out vec4 details;
layout(location=4) flat out int material;
layout(location=5) out float skyShift;

#ifdef PANEL_STAGE
#include "cockpit_flood.glsl"
#endif
void main(){
    Vertex v=vertices[gl_VertexIndex];
    int part=int(v.param.z);
    vec3 n=v.normal.xyz,p=v.point.xyz;
    material=int(v.point.w);
    if(part==1||part==2){
        float a=part==1?craft.rotors.x:craft.rotors.y;
        float c=cos(a),s=sin(a);
        mat2 r=mat2(c,-s,s,c);
        p.xz=r*p.xz;
        n.xz=r*n.xz;
    }
    if(part>=3&&part<=5)cockpitMotion(part,p,n);
    if(part>=6&&part<=9)pilotMotion(v.param.z,p,n);
    vec4 transfer=unpackAircraftLight(v.normal.w);
    if(part>=15&&part<=18)transfer=airbrakeLight(transfer,v.param.z,craft.controls.w);
    // Chart positions stay attached to the skin as each control moves.
    localPos=p;
    if(part>=10&&part<=18)surfaceMotion(part,p,n,transfer.xyz);
#ifndef PANEL_STAGE
    wingSweep(craft.instruments.x,part,p,n,transfer.xyz);
#endif
    skyShift=.75*dot(transfer.xyz,vec3(craft.right.z,craft.forward.z,craft.up.z));
    details=vec4(v.param.xy,transfer.w,v.param.w);
    relative=bodyAxes()*p+craft.origin.xyz;
    normal=bodyAxes()*n;
#ifdef PANEL_STAGE
    cockpitIrradiance(relative);
#endif
#ifdef REFLECTED_PASS
    gl_Position=rearProject(p);
#else
    if(craft.engine.w>.5){
        vec3 s=lightSpace(relative);
        gl_Position=vec4(2.*s.xy-1.,s.z,1.);
    }else gl_Position=project(lens,relative);
#endif
}
