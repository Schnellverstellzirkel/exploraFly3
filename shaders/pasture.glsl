#ifndef FLY_PASTURE
#define FLY_PASTURE

// Distance to the footprint of a surveyed strip, including its ends.
// Maintenance extends well beyond the paved shoulder on either side.
float stripSetback(vec2 p,vec4 axis,float width){
    vec2 d=axis.zw-axis.xy;
    float extent=length(d);
    vec2 along=d/extent;
    vec2 v=p-.5*(axis.xy+axis.zw);
    vec2 q=vec2(dot(v,vec2(along.y,-along.x)),dot(v,along));
    return length(max(abs(q)-vec2(width,.5*extent),vec2(0.)));
}

float tendedField(vec2 p){
    float d=min(stripSetback(p,runway12,halfWidth12),stripSetback(p,runway03,halfWidth03));
    return 1.-smoothstep(150.,240.,d);
}
#endif
