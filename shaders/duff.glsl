// Contact and resource fields integrated over a surveyed stand. The
// active circle always lies inside the complete splat footprint.
layout(binding=32) uniform sampler2D duffMap;
vec4 forestInfluence(vec3 point) {
    if(forestBed.w==0. || dot(point,point)>=1225.)return vec4(0.);
    vec2 sampleAt=.5+(point.xy-forestBed.xy)*forestBed.z;
    return textureLod(duffMap,sampleAt,0.)*(1.-smoothstep(22.,35.,length(point)));
}
struct GroundLayer {
    float cover,green,lichen;
};
// Root competition excludes other plants and steep faces shed their
// litter. Local wetness lets green growth return in irregular colonies.
GroundLayer succession(vec4 field,vec2 metres,float slope,float damp) {
    float patchiness=landNoise(metres*.57);
    float detail=landNoise(mat2(3.21,2.4,-2.4,3.21)*metres);
    float organic=dot(field.ba,vec2(1.))+.4*field.g;
    float wet=.30*damp+.48*patchiness+.22*detail;
    float green=smoothstep(.22,.71,wet+.07*field.a-.12*field.b-.33*field.g);
    float lichen=smoothstep(.74,.97,.45*patchiness+.55*detail+.24*(1.-slope));
    float cover=smoothstep(.028,.39,organic*(.67+.62*detail))*smoothstep(.26,.64,slope);
    return GroundLayer(cover,green,lichen);
}
