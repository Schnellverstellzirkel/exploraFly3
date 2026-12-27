// Both the branch mesh and the projected canopy use the same local light
// and per-tree reflectance. Air, the rotating propeller and the windshield
// are resolved once on the final visible surface in the main light pass.
vec3 woodLight(vec3 beam,vec3 sky,uint seed){
    float age=float((seed>>19)&255u)/255.;
    vec3 tint=mix(vec3(.86,.95,1.),vec3(1.22,1.08,.91),age);
    return tint*(vec3(1.86,1.69,1.35)*beam+vec3(1.04,1.16,1.30)*sky);
}
float standNoise(vec2 p){
    return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));
}
