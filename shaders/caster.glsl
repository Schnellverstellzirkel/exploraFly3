#ifdef CAST_ONLY
#include "aircraftlight_focus.glsl"
#endif
// Orthographic light space with its origin locked to the aircraft.
// All inputs in camera-relative metres, including the terrain receivers.
vec3 lightSpace(vec3 p) {
    vec3 d=p-wingCentre.xyz;
    vec3 uv=vec3(dot(d,lightX.xyz),dot(d,lightY.xyz),dot(d,sun.xyz)*lightX.w)+.5;
#ifdef CAST_ONLY
    if(craft.engine.w>2.5)uv.xy=cockpitProjection(uv.xy);
#endif
    return uv;
}
#ifndef CAST_ONLY
float blocker(sampler2D atlas,vec2 uv,float z){
    vec2 w=fract(uv*vec2(textureSize(atlas,0))-.5);
    vec4 depth=textureGather(atlas,uv);
    vec4 inside=step(vec4(.00001),depth)*smoothstep(vec4(z+.00021),vec4(z+.00052),depth);
    vec2 row=mix(inside.wx,inside.zy,w.x);
    return mix(row.x,row.y,w.y);
}
float planeShade(sampler2D atlas,vec3 p,vec3 n){
    if(wingCentre.w<.5)return 1.;
    float pixel=1./float(textureSize(atlas,0).x);
    float slope=sqrt(max(0.,1.-pow(max(0.,dot(n,sun.xyz)),2.)));
    vec3 uvz=lightSpace(p+n*(1.46*slope*pixel/lightX.w));
    if(any(greaterThan(abs(uvz.xy-.5),vec2(.5)))||uvz.z>=1.)return 1.;
    float penumbra=mix(.57,3.8,clamp(.24-uvz.z,0.,1.));
    float b=pixel*penumbra;
    float sum=blocker(atlas,uvz.xy+vec2(b,b*.29),uvz.z);
    sum+=blocker(atlas,uvz.xy-vec2(b,b*.29),uvz.z);
    sum+=blocker(atlas,uvz.xy+vec2(-b*.29,b),uvz.z);
    sum+=blocker(atlas,uvz.xy-vec2(-b*.29,b),uvz.z);
    return 1.-.25*sum;
}
#endif
