#version 460
#extension GL_GOOGLE_include_directive : require
#include "wyvern.glsl"
#include "sensor_scan.glsl"
#define CAST_ONLY
#include "caster.glsl"
layout(location=0) out vec3 localPos;
layout(location=1) out vec3 relative;
layout(location=2) out vec3 normal;
layout(location=3) out vec4 details;
layout(location=4) flat out int material;

// For short exposures, project the entire pitched blade onto one plane in
// front of the prism. Each identical blade owns a disjoint 90 degree sector.
vec3 sectors(float hub,float phi,float side,vec2 eye,float axial,bool light,float sweep,float guard){
    if(gl_VertexIndex>=36)return vec3(0.,hub,0.);
    float d=craft.controls.z+.001;
    float scale=light?1.:axial/(axial-d);
    vec2 shift=eye*(d/axial);
    float extra=length(shift)*scale;
    float radius=scale*craft.controls.x+extra+guard;
    float slope=tan(sweep);
    float width=(craft.controls.y*scale+extra+guard)/cos(sweep);
    float split=min(radius,width/(1.-slope));
    float edge=min(radius,width+radius*slope);
    const int seq[9]=int[9](0,1,2,1,3,4,1,4,2);
    int k=seq[gl_VertexIndex%9];
    vec2 align=vec2(sin(phi),cos(phi));
    int index=gl_VertexIndex/9;
    if((index&1)!=0)align=vec2(align.y,-align.x);
    if((index&2)!=0)align=-align;
    vec2 axis=vec2(align.y,-align.x)*side;
    float widthAt=k<3?split:edge;
    vec2 q=align*(k<3?split:radius)+axis*((k&1)==0?widthAt:-widthAt);
    if(k==0)q=vec2(0.);
    q=q/scale+shift;
    return vec3(q.x,hub+d*side,q.y);
}

// Grazing views and wide-open shutters use the complete swept prism.
vec3 prism(float hub,float guard){
    float a=float(gl_VertexIndex/12)*.392699081699;
    float b=a+.392699081699;
    float radius=(craft.controls.x+guard)/.9807852804;
    vec2 l=radius*vec2(sin(a),cos(a)),r=radius*vec2(sin(b),cos(b));
    int k=gl_VertexIndex%12;
    const int seq[12]=int[12](0,1,2,0,2,1,1,2,2,1,2,1);
    vec2 p=seq[k]==0?vec2(0.):(seq[k]==1?l:r);
    float s=(k<3||k==8||k>=10?1.:-1.)*(craft.controls.z+.001+guard);
    return vec3(p.x,hub+s,p.y);
}

void main(){
    bool light=craft.engine.w>.5;
    vec3 eye=transpose(bodyAxes())*(light?sun.xyz:-craft.origin.xyz);
    float side=light?eye.y:eye.y-.5*(craft.instruments.x+craft.instruments.y);
    bool front=(side>0.)==(gl_InstanceIndex==1);
    float hub=front?craft.instruments.x:craft.instruments.y;
    material=(front?1:-1)*(2-gl_InstanceIndex);
    float dy=light?eye.y:eye.y-hub;
    float halfTravel=abs(craft.rotors.z)*.05235987756*lens.offset.z;
    float phase=front?craft.rotors.x:craft.rotors.y;
    if(!light&&lightY.w!=0.) {
        vec3 p=craft.origin.xyz+craft.forward.xyz*hub;
        float z=dot(p,lens.forward.xyz);
        float rate=lightY.w*(craft.rotors.z*.10471975512);
        phase+=(front?rate:-rate)*horizontalScan(dot(p,lens.right.xyz),z,dot(p,p));
        // Normalizing a vector can move its tip by at most twice the
        // change in the vector divided by its original length. Bound the
        // entire blade prism in the scaled norm used by horizontalScan.
        float radius=length(craft.controls.xz);
        float norm=sqrt((2.*dot(p,p)+z*z)/3.);
        halfTravel+=abs(rate)*2.44949*radius/max(.001,norm);
    }
    float range=length(eye-vec3(0.,hub,0.))+craft.controls.x;
    float pixel=craft.instruments.w*(light?1./lightX.w:2.*lens.up.w*range);
    float guard=.708*pixel;
    if(halfTravel<.27&&abs(dy)>(light?.55:1.)&&length(eye.xz)<1.9*abs(dy)&&guard<.15)
        localPos=sectors(hub,phase,
                         sign(dy),eye.xz,abs(dy),light,halfTravel,guard*(1.+length(eye.xz)/abs(dy)));
    else localPos=prism(hub,guard);
    relative=bodyAxes()*localPos+craft.origin.xyz;
    normal=craft.forward.xyz;
    details=vec4(0.);
    if(light){
        vec3 q=lightSpace(relative);
        gl_Position=vec4(q.xy*2.-1.,q.z,1.);
    }else gl_Position=project(lens,relative);
}
