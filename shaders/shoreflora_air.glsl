#include "air.glsl"
#define CLOUD_VIEW_BINDING 8
#include "cloudview.glsl"

// Keep translucent air, opaque axial depth and foreground cloud termination
// identical to the surrounding land and forest.
vec4 shoreAtmosphere(vec3 localPoint,vec2 uv,vec3 source) {
    float d=length(localPoint);
    vec3 surface=travel(scatter,through,uv,d,source);
    float hit=d;
    cloudView(uv,localPoint/d,surface,hit);
    return vec4(surface,hit/(d*gl_FragCoord.w));
}
