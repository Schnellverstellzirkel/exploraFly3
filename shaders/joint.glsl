#include "shear.glsl"

float slip(float q,float z,int k) {
    vec2 t=slipPhase(q,z,k);
    float a=slipTexel(t,k).r;
    float b=slipTexel(5.17*t,k).r;
    float c=slipTexel(26.87*t,k).r;
    return dot(detail.xyz,vec3(a,b,c));
}
vec2 warp(vec3 p,float w){
    vec2 cell=mod(grid.anchor.xy,4096.)-2048.;
    vec2 xy=cell*grid.eye.w+grid.eye.xy+p.xy;
    float a=dot(rockU,xy), b=dot(rockV,xy);
    float dv=w*slip(a,p.z,0);
    float du=w*slip(b+dv,p.z,1);
    return dualU*du+dualV*dv;
}
