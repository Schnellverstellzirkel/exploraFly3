#ifndef SHUTTER_INTERVAL_GLSL
#define SHUTTER_INTERVAL_GLSL

// Cumulative integral of two uniform widths over a signed interval.
// The angular / linear coordinates must use the same units. Callers handle
// blade wrap and the zero-travel case separately.
float shutterInterval(vec2 band,float travel,float footprint) {
    float h=.5*(travel+footprint);
    float narrow=min(travel,footprint);
    vec2 x=max(h-abs(band),vec2(0.));
    vec2 d=min(x,vec2(narrow));
    vec2 c=d*(x-.5*d)/(travel*footprint);
    c=mix(c,1.-c,greaterThan(band,vec2(0.)));
    return clamp(c.y-c.x,0.,1.);
}

#endif
