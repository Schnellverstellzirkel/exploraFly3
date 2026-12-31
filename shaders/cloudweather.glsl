#ifndef FLY_CLOUD_WEATHER
#define FLY_CLOUD_WEATHER
#include "cloudconstants.glsl"

// Smooth cells on a skew, periodic lattice. Each row of A is a wave
// vector in cycles per weather tile. The key a*y-c*x changes by zero
// or det(A) at a tile wrap. We choose a odd and det(A) a power of two,
// so this single integer addresses all det(A) different cells.
float weatherNoise(vec2 tile,ivec4 A){
    vec2 p=vec2(dot(tile,vec2(A.xy)),dot(tile,vec2(A.zw)));
    ivec2 cell=ivec2(floor(p));
    int key=A.x*cell.y-A.z*cell.x;
    int mask=A.x*A.w-A.y*A.z-1;
    uvec4 h=uvec4((key+ivec4(0,-A.z,A.x,A.x-A.z))&mask);
    h=h*747796405u+2891336453u;
    h=((h>>((h>>28u)+4u))^h)*277803737u;
    vec4 values=vec4((h>>22u)^h)*(1./4294967296.);
    vec2 f=fract(p);
    vec2 t=f*f*(3.-2.*f);
    return mix(mix(values.x,values.y,t.x),mix(values.z,values.w,t.x),t.y);
}

// Jendersie & d'Eon, SIGGRAPH 2023, eqs. 3–7 at mean diameter 5.5 µm.
// HG supplies droplet diffraction, Draine the broader angular return.
// Both integrate to 1 over the sphere. Use a stable denominator at mu=1.
float dropletPhase(float mu){
    const vec2 g=vec2(.974458086,.515075297);
    const float alpha=17.688647,weight=.45420952;
    vec2 d=(1.-g)*(1.-g)+2.*g*(1.-mu);
    vec2 p=(1.-g*g)*(.25/pi)*inversesqrt(d)/d;
    p.y*=(1.+alpha*mu*mu)/(1.+alpha*(1.+2.*g.y*g.y)/3.);
    return mix(p.x,p.y,weight);
}

// Extinction per km and height in km. Keep the same background wet
// column in the aerial perspective volume and the open-sky closure.
const float marineExtinction=.007;
const float marineHeight=.43;
const float marineAlbedo=.95;
#endif
