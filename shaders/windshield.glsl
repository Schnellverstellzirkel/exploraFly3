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

// Approximate unpolarized two-interface transmission. Preserve Fresnel loss
// for rays near the sill. The reflection and transmitted scatter have
// different light sources and must be applied before the lens response.
float paneTransmission(float cosine) {
    float x = 1.-clamp(cosine,0.,1.);
    float f = .04+.96*x*x*x*x*x;
    return (1.-f)/(1.+f);
}

vec3 paneVeil(float mu, float film, vec3 skyFill, vec3 sunFill) {
    float lobe = forwardLobe(mu, 4.5);
    float core = forwardLobe(mu, 190.);
    return film * (skyFill + sunFill * (lobe + core));
}
#endif
