#ifndef FLY_WINDSCREEN_GLSL
#define FLY_WINDSCREEN_GLSL
#include "wind_table.inc"

struct ScreenHit {
    vec3 position;
    vec3 normal;
    float distanceMetres;
};

vec3 supportPlane(sampler2D surface,vec3 p,bool refine) {
    vec2 s=clamp(p.xz/max(.06,p.y),paneBounds.xy,paneBounds.zw);
    const vec2 size=vec2(paneColumns,paneRows);
    vec2 uv=(s-paneBounds.xy)*((size-1.)/(size*(paneBounds.zw-paneBounds.xy)))+.5/size;
    vec4 samplePlane=paneBias+paneRange*textureLod(surface,uv,0.);
    vec3 n=samplePlane.xyz;
    // The value and the tangent at each lattice point give opposite
    // interpolation biases. Averaging cancels the entire quadratic term.
    if(refine)n.y+=.5*(samplePlane.w-dot(n,vec3(s.x,1.,s.y)));
    return n;
}

float planeRange(vec3 eye,vec3 d,vec3 n) {
    return clamp((1.-dot(eye,n))/max(.05,dot(d,n)),.06,2.);
}

// A secant from the nominal eye provides the initial bearing. A second
// plane through the predicted hit resolves parallax at the actual eye.
ScreenHit screenHit(sampler2D surface,vec3 eye,vec3 d) {
    vec3 n=supportPlane(surface,eye+.78*d,false);
    float t=planeRange(eye,d,n);
    n=supportPlane(surface,eye+t*d,true);
    t=planeRange(eye,d,n);
    return ScreenHit(eye+t*d,normalize(n),t);
}

#endif
