// Written only during mesh upload. Keep the high byte between 1 and
// 126 to avoid denormal and non-finite bit patterns in the float slot.
float packAircraftLight(vec4 v) {
    vec3 moment=round(clamp(v.xyz,-.25,.25)*vec3(508.,508.,248.))+vec3(128.,128.,64.);
    return uintBitsToFloat(packUnorm4x8(vec4(v.w,moment/255.)));
}
vec4 unpackAircraftLight(float value) {
    vec4 u=unpackUnorm4x8(floatBitsToUint(value));
    return vec4((u.yzw*255.-vec3(128.,128.,64.))/vec3(508.,508.,248.),u.x);
}

// Brake IDs 15..18 have at least 19 fractional bits. Reserve zero
// for a missing second pose, including untreated procedural vertices.
float packAirbrakeLight(float part,vec4 v,float mid) {
    uvec3 d=uvec3(round(clamp(v.xyz,-.25,.25)*12.)+3.);
    uint word=uint(round(v.w*63.))|(uint(round(mid*15.))<<6u)|
              (d.x<<10u)|(d.y<<13u)|(d.z<<16u);
    return floor(part)+float(word+1u)*(1./524288.);
}
vec4 airbrakeLight(vec4 neutral,float part,float command) {
    uint raw=uint(fract(part)*524288.);
    if(raw==0u)return neutral;
    uint word=raw-1u;
    uvec3 d=(uvec3(word)>>uvec3(10,13,16))&7u;
    vec4 opened=vec4((vec3(d)-3.)*(1./12.),float(word&63u)*(1./63.));
    float middle=float((word>>6u)&15u)*(1./15.);
    float t=clamp(command,0.,1.);
    vec4 v=mix(neutral,opened,t);
    // Fit the scalar to the three actual measurements. Keep the two
    // directional endpoints in body space as the brake rotates.
    float error=middle-.5*(neutral.w+opened.w);
    v.w=clamp(v.w+4.*t*(1.-t)*error,0.,1.);
    return v;
}

// Cosine-weighted sky energy is exactly (1+n.z)/2 without geometry.
// The first nonconstant Legendre coefficient of the sky hemisphere is
// 3/4. Use it only for the deviation caused by the occluding geometry.
float aircraftSky(float nz,float visibility,float shift) {
    float sky=.5+.5*nz;
    float energy=clamp(visibility*sky+shift,max(0.,visibility+sky-1.),min(visibility,sky));
    return energy/max(visibility,1./65536.);
}
