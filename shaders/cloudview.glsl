#include "cloudcolor.glsl"
layout(binding=CLOUD_VIEW_BINDING) uniform sampler2D cloudLayer;

// The chart is convex along each view ray. If both endpoints lie below
// the layer, no cloud can intervene. Keep original high-resolution
// terrain silhouettes even when the radiance grid is coarser.
void cloudView(vec2 uv,vec3 ray,inout vec3 light,inout float hit){
    if(weather.w<=0.)return;
#ifdef MIRRORED
    float eye=2.*options.z-grid.eye.z;
#else
    float eye=grid.eye.z;
#endif
    if(eye<weather.z&&hit<65000.&&eye+hit*ray.z+dropAt(hit*ray.xy)<weather.z)return;
    vec4 q=textureLod(cloudLayer,uv,0.);
    if(q.z<=.00001)return;
    float d=q.w/q.z;
    // A filtered cloud texel describes a volume by its mean depth. Fade
    // its contribution as that mean crosses a slope or approaches the far
    // horizon limit, preserving clear sky and seamless marine horizon haze.
    float opacity=q.z*(1.-smoothstep(52000.,64500.,d));
    if(opacity<=0.)return;
    if(hit<65000.){
        float width=clamp(.035*d,32.,240.);
        opacity*=smoothstep(-width,width,hit-d);
        if(opacity<=0.)return;
    }
    vec3 cloud=cloudRadiance(q,eye+d*ray.z+dropAt(d*ray.xy),d*ray.xy)/q.z;
#ifdef MIRRORED
    float segment=max(0.,d-(grid.eye.z-options.z)/max(ray.z,.0001));
    float h=max(.0,.001*(options.z+.5*segment*ray.z));
    vec3 tr=exp(-.001*segment*(rayleigh*exp(-h/8.)+mieLoss*exp(-h/1.2)));
    cloud=mix(skyAt(ray),cloud,tr);
#else
    cloud=travel(scatter,through,uv,d,cloud);
#endif
    light=mix(light,cloud,opacity);
#ifdef MIRRORED
    // Water offsets scale with 1 - receiverDistance / hit. Blend in that
    // same space so a translucent cloud does not switch the reflection
    // between the cloud layer and the background at half opacity.
    hit=1./mix(1./hit,1./max(d,.001),clamp(opacity,0.,1.));
#else
    if(opacity>.5)hit=min(d,hit);
#endif
}
