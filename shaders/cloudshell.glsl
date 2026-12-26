#include "cloudconstants.glsl"

// Intersect the actual eye-tangent chart used by dropAt, with altitude
// measured from a particular cloud boundary. Factoring both the radius
// difference and the smaller root keeps shallow views accurate.
vec2 cloudRoots(float h,float dz){
    float p=(earthMeters+h)*dz;
    float c=h*(2.*earthMeters+h);
    float det=fma(p,p,-c);
    if(det<=0.)return vec2(0.);
    float d=sqrt(det);
    if(p<0.)return vec2(c/(-p+d),-p+d);
    return vec2(-p-d,c/(-p-d));
}

// Return the nonnegative segments inside the shell up to the first
// occluder. Grazing rays can leave the layer and reenter farther away.
vec4 cloudBand(float relativeHeight,float dz,float limit){
    vec2 span=clamp(cloudRoots(relativeHeight-cloudDepth,dz),0.,limit);
    vec2 cut=clamp(cloudRoots(relativeHeight,dz),span.x,span.y);
    return cut.x>span.x?vec4(span.x,cut,span.y):vec4(cut.y,span.y,span.yy);
}
