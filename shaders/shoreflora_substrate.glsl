// Project the green fraction onto upward-facing ground, as for
// rootedGround at neutral landform and negligible canopy.
float substrateGreen(float ndvi,float up) {
    float growth=clamp((ndvi-.08)/.76,0.,1.);
    return growth*mix(1.,growth,.34)*clamp(up*(1.+.21*smoothstep(.28,.92,up)),0.,1.);
}

// The same receiver supplies coloured ground bounce and the chromatic
// return under a projected shadow. The chart spans both damp slabs and
// the water line. Its last two bytes encode levels instead of vegetation.
vec3 stoneSubstrate(vec4 cover,bool bank,float green) {
    float tint=2.*cover.x;
    if(bank)return mix(vec3(.105,.100,.089)*tint,vec3(.022,.041,.045),.6);
    return mix(vec3(.142,.133,.113)*tint,vec3(.053,.081,.027),green);
}
