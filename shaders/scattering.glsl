#ifndef FLY_SCATTERING_GLSL
#define FLY_SCATTERING_GLSL

// Angular lobes use the cosine between the light and the outgoing camera ray.
// Peak normalization lets a fitted source specify radiance along its axis.
// 'width' is 2g/(1-g)^2 for asymmetry parameter g.
float forwardLobe(float mu, float width) {
    float q = inversesqrt(1. + width * max(0., 1. - mu));
    return .5 * (1. + mu*mu) * q*q*q;
}

// The vertical marginal of the angular cone is 3(1-x*x)/4 on [-1,1].
// Return its mass above the skyline and the first moment conditional on
// being visible. Cancelling the common (1-t)^2 avoids 0/0 at the horizon.
vec2 clippedCone(float elevation,float cutoff,float radius) {
    float t=clamp((cutoff-elevation)/radius,-1.,1.);
    return vec2(.25*(1.-t)*(1.-t)*(2.+t),.75*radius*(1.+t)*(1.+t)/(2.+t));
}

// Integral of a layer whose density halves every H metres. The logarithmic
// mean of the endpoint densities is exact along a straight segment. Use the
// midpoint limit at grazing incidence where the difference loses precision.
float columnDensity(float start, float end, float invH) {
    float a = max(0., start) * invH;
    float b = max(0., end) * invH;
    float q = abs(a-b);
    float top = exp2(-min(a,b));
    float integral = q < .01 ? 1. - (.34657359 - .08007550*q)*q
                             : (1. - exp2(-q)) * 1.44269504/q;
    return top * integral;
}

struct AirColumn {
    vec3 inscatter;
    float through;
};

vec3 transmit(AirColumn air, vec3 radiance) {
    return radiance * air.through + air.inscatter;
}

// A mixed layer above a denser low aerosol layer. 'loss' is in half-value
// lengths per metre. Both layers share one analytic optical path. Integrate
// the attenuated source separately so it vanishes at zero range.
AirColumn lowAir(float eye, float height, float range, vec2 loss, vec2 invH,
                 vec3 source, vec3 boundary) {
    vec2 column = vec2(columnDensity(eye, height, invH.x),
                       columnDensity(eye, height, invH.y));
    vec2 tr = exp2(-range * loss * column);
    return AirColumn(source * (1. - tr.x) + boundary * (1. - tr.y), tr.x);
}
#endif
