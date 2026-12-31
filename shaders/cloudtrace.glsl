#ifndef FLY_CLOUD_TRACE
#define FLY_CLOUD_TRACE
#include "cloudshell.glsl"
#include "clouddistance.glsl"
#include "cloudsource.glsl"

const float cloudLimit=112000.;

// Distance and its inverse for a quadratic partition. Crossing a patch
// of clear sky can omit whole bins without offsetting later samples.
// Expand intervals fourfold beyond the end of the mist volume, where
// pixel footprints and atmospheric attenuation suppress fine structure.
float cloudIndex(float t,vec2 stride) {
    t=min(t,64000.+.25*(t-64000.));
    return floor(2.*t/(stride.x+sqrt(stride.x*stride.x+2.*stride.y*t)));
}
float cloudKnot(float k,vec2 stride) {
    float t=k*(stride.x+.5*stride.y*k);
    return max(t,64000.+4.*(t-64000.));
}

// Premultiplied response to direct and diffuse illumination, opacity,
// and first moment of distance. Distances use the eye-tangent chart.
vec4 cloudTrace(sampler3D field,vec3 ray,float height,float limit,vec2 stride,vec2 offset,float pixelAngle){
    if(weather.w<=0.)return vec4(0.);
    float relative=height-weather.z;
    vec4 segments=cloudBand(relative,ray.z,min(limit,cloudLimit));
    if(segments.x>=segments.y)return vec4(0.);
    float mu=clamp(dot(ray,sun.xyz),-1.,1.);
    float angle=cloudAngle(mu);
    // Single scattering from the collimated beam has no preceding
    // lateral random walk. Keep this term from the slab solver intact.
    const float g=.862;
    float den=1.+g*g-2.*g*mu;
    float primary=((1.-g*g)*.07957747)*inversesqrt(den)/den;
    float threshold=angle<.03?1.e-6:1./512.;
    float T=1.;
    vec4 sum=vec4(0.);
    for(int interval=0;interval<2;interval++){
        float first=segments.x,last=segments.y;
        if(first>=last)break;
        float k=cloudIndex(first,stride);
        float start=first;
        // Allow one bin for a partially covered endpoint and a second
        // for the last-bit error of the inverse at an exact knot.
        int maxBins=2+int(cloudIndex(last,stride)-k);
        for(int visited=0;visited<maxBins&&start<last;++visited){
            float end=min(last,cloudKnot(k+1.,stride));
            float t=.5*(start+end);
            vec2 lateral=t*ray.xy;
            float altitude=relative+t*ray.z+dropAt(lateral);
            vec3 uv=vec3((weather.xy+offset+lateral)/cloudPeriod,altitude/cloudDepth);
            vec4 medium=textureLod(field,uv,0.);
            float width=max(0.,end-start);
            k+=1.;
            start=end;
            medium.g=cloudDensity(medium.g);
            if(medium.g>0.){
#ifdef FLY_CLOUD_DETAIL
                medium.g=cloudDetail(uv,medium.g,t*pixelAngle);
#endif
                vec2 source=cloudSource(medium.ra,angle);
                // The slab is unbounded across the beam. A finite bank
                // loses diffuse photons through the sides. Approximate
                // one diffuse return by six axes, preserving the axial
                // pair and weighting the other four by local support.
                vec2 node=41.*medium.ra;
                vec2 path=mix(exp2((node-17.)*.25),node*.0625,lessThan(node,vec2(1.)));
                float diffuse=max(0.,source.x-primary*exp(-path.x));
                // Only the fraction that has lost directional memory
                // over the reduced optical depth can diffuse sideways.
                float scattered=1.-exp(-(1.-g)*(path.x+path.y));
                float escape=scattered*min(1.,medium.b/cloudDistanceZero);
                source.x-=(2./3.)*escape*diffuse;
                float next=T*exp(-cloudExtinction*width*medium.g);
                sum+=(T-next)*vec4(source,1.,t);
                T=next;
                if(T<threshold)return sum;
            }else{
                // Curvature changes the vertical velocity by less than
                // 1.76% within 112 km on the local tangent chart.
                float squared=cloudStepSquared(medium);
                if(squared>width*width){
                    float skip=.982*sqrt(squared);
                    k=max(k,cloudIndex(t+skip,stride));
                    start=cloudKnot(k,stride);
                }
            }
        }
        segments.xy=segments.zw;
    }
    return sum;
}

vec4 cloudTrace(sampler3D field,vec3 ray,float height,float limit,vec2 stride,vec2 offset){
    return cloudTrace(field,ray,height,limit,stride,offset,0.);
}
vec4 cloudTrace(sampler3D field,vec3 ray,float height,float limit,vec2 stride){
    return cloudTrace(field,ray,height,limit,stride,vec2(0.));
}
#endif
