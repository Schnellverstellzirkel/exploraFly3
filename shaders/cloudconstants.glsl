#ifndef FLY_CLOUD_CONSTANTS
#define FLY_CLOUD_CONSTANTS
const float cloudPeriod=32768.;
const float cloudDepth=2048.;
// Model water loading in kg/m³, droplet radius in metres. Extinction
// efficiency for 10 µm liquid droplets from MODIS Collection 6, band 1.
const float cloudExtinction=(3.*2.1*.00011)/(4.*.000010*1000.);

// Interpolate the signed saturation excess before condensing it.
// 128 is the dry boundary. 248 is the fully condensed reference.
float cloudDensity(float potential){
    return smoothstep(128./255.,248./255.,potential);
}

vec2 cloudSlope(vec3 direction) {
    return direction.xy/max(direction.z,.06);
}

vec2 cloudFlux(sampler2D slabs,float opticalDepth,float cosine) {
    if(opticalDepth<1./4096.)return vec2(1.);
    vec2 a=vec2(cosine,(log2(opticalDepth)+12.)/18.);
    vec2 size=textureSize(slabs,0);
    return textureLod(slabs,(.5+a*(size-1.))/size,0.).rg;
}
// A zero endpoint followed by quarter-octaves from 2^-4 to 2^6.
vec2 cloudCoord(vec2 opticalDepth){
    vec2 node=mix(17.+4.*log2(max(opticalDepth,vec2(.0625))),16.*opticalDepth,lessThan(opticalDepth,vec2(.0625)));
    return min(node*(1./41.),vec2(1.));
}
#endif
