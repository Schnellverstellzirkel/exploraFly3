// Two independent linear RGB coefficients per visible surface. Encode
// R10 G10 B9 after a square-root transfer into 15 + 14 bits. Both halves
// are finite *normal* half-floats. The last channel is strictly positive,
// distinguishing foliage from cleared (0) and aircraft (<0) in the HDR
// attachment before lighting. The conversion through RGBA16F is exact.
vec2 packFoliage(vec3 value) {
    uvec3 q=uvec3(sqrt(clamp(value,0.,1.))*vec3(1023.,1023.,511.)+.5);
    uint word=q.r|(q.g<<10)|(q.b<<20);
    uint lo=((word&0x3fffu)+0x400u)|((word&0x4000u)<<1);
    uint hi=(word>>15)+0x400u;
    return unpackHalf2x16(lo|(hi<<16));
}
vec3 unpackFoliage(vec2 pair) {
    uint bits=packHalf2x16(pair);
    uint word=((bits&0x7fffu)-0x400u)|((bits&0x8000u)>>1)|(((bits>>16)-0x400u)<<15);
    vec3 q=vec3(word&1023u,(word>>10)&1023u,word>>20)*vec3(1./1023.,1./1023.,1./511.);
    return q*q;
}
