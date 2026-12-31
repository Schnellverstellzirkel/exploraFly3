#ifndef FLY_CLOUD_SKY
#define FLY_CLOUD_SKY
#include "cloudtrace.glsl"
#include "cloudcolor.glsl"

// Low-resolution surround probe. Its clear background approximates the
// in-scattered air radiance for long paths. Main view uses the mist grid.
vec3 cloudSky(sampler3D field,vec3 ray,float height,float limit,vec3 background,vec2 offset){
    vec4 q=cloudTrace(field,ray,height,limit>=64000.?cloudLimit:limit,vec2(40.,.128),offset);
    if(q.z<=0.)return background;
    float d=q.w/q.z;
    float h=max(.0,.001*(height+.5*d*ray.z));
    vec3 tr=exp(-.001*d*(rayleigh*exp(-h/8.)+mieLoss*exp(-h/1.2)));
    return background+tr*(1.-smoothstep(cloudFade,cloudLimit,d))*(cloudRadiance(q,height+d*ray.z+dropAt(d*ray.xy),offset+d*ray.xy)-q.z*background);
}
vec3 cloudSky(sampler3D field,vec3 ray,float height,float limit,vec3 background){
    return cloudSky(field,ray,height,limit,background,vec2(0.));
}
#endif
