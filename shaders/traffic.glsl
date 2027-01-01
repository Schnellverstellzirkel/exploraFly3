// The same wheel support plane drives the body and its swept shadow.
struct Pose {
    vec4 origin;               // eye-relative metres, suspension twist
    vec4 right,forward,up;     // unit vectors, half width/length and height
    vec4 paint,axles;          // base colour/type, half wheelbase/radius/spin/belt
    vec4 cabin;                // back, front, crew cab, parked
};
layout(binding=2,std430) readonly buffer Fleet { Pose poses[]; };
mat3 basis(Pose p) { return mat3(p.right.xyz,p.forward.xyz,p.up.xyz); }
vec2 sweep(Pose p) {
    vec3 sun=sunlight.xyz*basis(p);
    return -sun.xy/max(.1,sun.z);
}
