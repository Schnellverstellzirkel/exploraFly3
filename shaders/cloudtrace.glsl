#ifndef FLY_CLOUD_TRACE
#define FLY_CLOUD_TRACE
#include "cloudshell.glsl"
#include "clouddistance.glsl"
#include "cloudsource.glsl"

// Distance and its inverse for a quadratic partition. Crossing a patch
// of clear sky can omit whole bins without offsetting later samples.
float cloudIndex(float t,vec2 stride) {
    return floor(2.*t/(stride.x+sqrt(stride.x*stride.x+2.*stride.y*t)));
}
float cloudKnot(float k,vec2 stride) {
    return k*(stride.x+.5*stride.y*k);
}

// Premultiplied response to direct and diffuse illumination, opacity,
// and first moment of distance. Distances use the eye-tangent chart.
vec4 cloudTrace(sampler3D field,vec3 ray,float height,float limit,vec2 stride,vec2 offset,float pixelAngle){
    if(weather.w<=0.)return vec4(0.);
    float relative=height-weather.z;
    vec4 segments=cloudBand(relative,ray.z,min(limit,65000.));
    if(segments.x>=segments.y)return vec4(0.);
    float angle=cloudAngle(dot(ray,sun.xyz));
    float threshold=angle<.03?1.e-6:1./512.;
    float T=1.;
    vec4 sum=vec4(0.);
    for(int interval=0;interval<2;interval++){
        float first=segments.x,last=segments.y;
        if(first>=last)break;
        float k=cloudIndex(first,stride);
        float start=first;
        // Each quadratic bin is at least stride.x metres wide. Allow
        // one more bin for partial intervals at either end of the range.
        int maxBins=1+int(ceil((last-first)/stride.x));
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
                float next=T*exp(-cloudExtinction*width*medium.g);
                sum+=(T-next)*vec4(source,1.,t);
                T=next;
                if(T<threshold)return sum;
            }else{
                // Curvature changes the vertical velocity by less than
                // 1.03% within 65 km on the local tangent chart.
                float squared=cloudStepSquared(medium);
                if(squared>width*width){
                    float skip=.989*sqrt(squared);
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
