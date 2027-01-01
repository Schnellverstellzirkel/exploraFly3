// The same receiver supplies coloured ground bounce and the chromatic
// return under a projected shadow. The chart spans both damp slabs and
// the water line. Its last two bytes encode levels instead of vegetation.
vec3 stoneSubstrate(vec4 cover,bool bank) {
    float tint=2.*cover.x;
    if(bank)return mix(vec3(.105,.100,.089)*tint,vec3(.022,.041,.045),.6);
    return mix(vec3(.142,.133,.113)*tint,vec3(.053,.081,.027),smoothstep(.2,.8,cover.w));
}
