float landscapeSeed(ivec2 cell) {
    uvec2 v=uvec2(cell);
    uint k=v.x*0x9e3779b9u+v.y*0x85ebca77u;
    k=(k^(k>>16))*0x7feb352du;
    k=(k^(k>>15))*0x846ca68bu;
    return float((k^(k>>16))>>8)*(1./16777216.);
}
float landNoise(vec2 p) {
    ivec2 i=ivec2(floor(p));
    vec2 f=fract(p);
    f=f*f*(3.-2.*f);
    return mix(mix(landscapeSeed(i),landscapeSeed(i+ivec2(1,0)),f.x),
               mix(landscapeSeed(i+ivec2(0,1)),landscapeSeed(i+1),f.x),f.y);
}

// A static seasonal accumulation proxy. North-facing pockets stay colder.
// Sheltered depressions keep drifts, steep and convex faces expose stone.
float snowCover(vec3 p,vec3 macro,vec3 n,vec4 shape,float variation,float deposit,float footprint) {
    float shelter=clamp(.5-shape.a,-.5,.5);
    float retention=clamp(.48*macro.z+.52*n.z,0.,1.);
    float exposure=dot(macro.xy,vec2(-.42,.91));
    float level=p.z-1130.+165.*exposure+290.*shelter+225.*variation;
    level+=220.*(.58-deposit)+125.*(.75-shape.b);
    float supply=clamp(level,-420.,330.);
    float grade=smoothstep(.35,.91,retention);
    float mask=supply-485.*(1.-grade)+72.;
    float width=clamp(19.+footprint*4.,21.,130.);
    return smoothstep(-width,width,mask);
}
