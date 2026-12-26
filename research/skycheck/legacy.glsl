vec2 oldSkyCoords(vec3 ray,vec3 sun,float limb) {
    float q=dot(ray.xy,ray.xy)*dot(sun.xy,sun.xy);
    float c=dot(ray.xy,sun.xy)*inversesqrt(max(q,1.e-16));
    float latitude=asin(clamp(ray.z,-1.,1.));
    float a=latitude-limb;
    float f=a/(.5*pi-sign(a)*limb);
    return vec2(sqrt(clamp(.5-.5*c,0.,1.)),.5+.5*sign(f)*sqrt(abs(f)));
}
vec3 oldSkyColor(sampler2D lut,vec3 ray,vec3 sun,float limb) {
    return atLut(lut,oldSkyCoords(ray,sun,limb));
}

float oldSolarDisc(vec3 ray,vec3 sun,float pixelRadius) {
    float chord=length(ray-sun);
    const float apparent=.00465;
    float disc=(1.-smoothstep(apparent-pixelRadius,apparent+pixelRadius,chord))/(pi*apparent*apparent);
    // A soft inverse-square halo. On the sphere, dΩ = π d(chord²).
    // Cores of different widths thus have the same integrated throughput.
    const float core2=.006*.006;
    const float norm=1./(pi*log(1.+4./core2));
    return mix(disc,norm/(chord*chord+core2),.009);
}
