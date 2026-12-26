#ifndef FLY_CLOUD_SOURCE
#define FLY_CLOUD_SOURCE
layout(binding=CLOUD_SOURCE_BINDING) uniform sampler3D cloudTable;

#include "cloudconstants.glsl"
float cloudAngle(float cosine){
    float v=sqrt(clamp(.5-.5*cosine,0.,1.));
    return 2.*v/(1.+v);
}

// A unit beam normal to the model slab and a unit-radiance hemisphere.
// Constant radiance on the opposite hemisphere has response 1-result.g.
vec2 cloudSource(vec2 depths,float angle){
    vec3 n=vec3(textureSize(cloudTable,0));
    return textureLod(cloudTable,(.5+vec3(depths,angle)*(n-1.))/n,0.).rg;
}
#endif
