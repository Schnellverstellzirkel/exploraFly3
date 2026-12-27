#ifndef FLY_WINDSHIELD_GLSL
#define FLY_WINDSHIELD_GLSL
#include "scattering.glsl"

// Directional glare from a thin, worn transparency. All directions use
// the same (world or observer) basis. Distances on the sheet are metres.
struct Pane {
    vec2 uv;
    float cosine;
    float footprint;
    float side;
};

// Front pane y + rake*z + curvature*x^2 = offset. Solving in cabin space
// keeps a blemish attached to the aircraft during head turns and zoom.
Pane curvedScreen(vec3 eye, vec3 ray, float anglePerPixel,
                  float offset, float rake, float curvature, float halfWidth) {
    float a = curvature * ray.x * ray.x;
    float b = ray.y + rake*ray.z + 2.*curvature*eye.x*ray.x;
    float c = offset - eye.y - rake*eye.z - curvature*eye.x*eye.x;
    float depth = 2.*c/max(.01,b + sqrt(max(0.,b*b + 4.*a*c)));
    float wall = (halfWidth-sign(ray.x)*eye.x)/max(.001,abs(ray.x));
    // A rounded shoulder joins the flat side pane to the curved screen.
    float side = smoothstep(-.075,.075,depth-wall);
    float t = clamp(min(depth, wall),.04,2.);
    vec3 hit = eye + ray*t;
    vec3 n = normalize(vec3(2.*curvature*hit.x,1.,rake));
    vec2 uv = vec2(hit.x + sign(ray.x)*max(0.,offset-rake*hit.z-curvature*hit.x*hit.x-hit.y),
                   hit.z*sqrt(1.+rake*rake));
    float cosine = mix(abs(dot(n,ray)), abs(ray.x), side);
    return Pane(uv,cosine,anglePerPixel*t/max(.16,cosine),side);
}

// A planar light with a polished edge, measured in the plane's own
// right/up basis. Intersect the actual observer ray to preserve parallax.
Pane flatScreen(vec3 eye,vec3 ray,float anglePerPixel,vec3 centre,vec3 normal,
                vec3 right,vec3 up) {
    float cosine=dot(normal,ray);
    float t=clamp(dot(centre-eye,normal)/max(.04,cosine),.04,2.);
    vec3 local=eye+ray*t-centre;
    return Pane(vec2(dot(local,right),dot(local,up)),abs(cosine),
                anglePerPixel*t/max(.16,abs(cosine)),1.);
}

// Finite-radius scatter from a backlit metal return in the plane of
// the aperture. The half-width is in metres. Only the sun-facing side
// contributes. Integrating a wider footprint lowers the peak.
float edgeScatter(Pane p,float halfWidth,float incidence) {
    float w2=halfWidth*halfWidth;
    float total=w2+p.footprint*p.footprint;
    float shape=total/(total+dot(p.uv,p.uv));
    return max(0.,incidence)*shape*shape*w2/total;
}

// Approximate unpolarized two-interface transmission. Preserve Fresnel loss
// for rays near the sill. The reflection and transmitted scatter have
// different light sources and must be applied before the lens response.
float paneTransmission(float cosine) {
    float x = 1.-clamp(cosine,0.,1.);
    float f = .04+.96*x*x*x*x*x;
    return (1.-f)/(1.+f);
}

// Directional veiling glare. Mix the scene with the angular field collected
// by the scattering layer. Handle the direct solar core separately.
AirColumn paneVeil(float mu,float film,vec3 skyFill,vec3 cone,vec3 sunFill) {
    float q=1./(1.+6.73*max(0.,1.-mu));
    float core=forwardLobe(mu,190.);
    return AirColumn(film*(skyFill+cone*q*q+sunFill*core),1.-film*.40*q*q);
}
#endif
