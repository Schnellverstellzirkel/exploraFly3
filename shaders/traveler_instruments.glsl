layout(push_constant) uniform Instruments {
    vec4 flight; // equivalent airspeed (m/s), MSL (m), climb (m/s), shaft rpm
    vec4 aim;    // yoke right and aft [-1, 1], throttle [0, 1], reserved
};
