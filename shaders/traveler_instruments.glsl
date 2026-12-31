layout(push_constant) uniform Instruments {
    vec4 flight; // equivalent airspeed (m/s), MSL (m), climb (m/s), shaft rpm
    vec4 aim;    // yoke right and aft [-1, 1], throttle and flaps [0, 1]
};

// Same roll about the measured shaft as traveler::datum().
mat3 airframe() {
#include "traveler_axis.inc"
    vec3 f=normalize(axis);
    vec3 r=normalize(right*.9968484+cross(right,f)*.0793292);
    return mat3(r,f,cross(r,f));
}
