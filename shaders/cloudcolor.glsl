#ifndef FLY_CLOUD_COLOR
#define FLY_CLOUD_COLOR
// Cloud incident radiance belongs to the scattering altitude. Interpolate
// the relative beam slope in Rayleigh cross section. The remaining term
// is spectrally neutral over this layer, below the ozone profile.
vec3 cloudRadiance(vec4 transfer,float height,vec2 relativeXY){
    float z=clamp((height-weather.z)*(2./cloudDepth)-1.,-1.,1.);
    const vec3 band=(rayleigh-rayleigh.x)/(rayleigh.z-rayleigh.x);
    vec3 slope=mix(vec3(cloudBeam.w),vec3(cloudDiffuse.w),band);
    vec3 beam=cloudBeam.rgb*(1.+z*slope);
    vec3 sky=cloudDiffuse.rgb*(1.-z*(cloudDepth/16000.));
    // Hemispheres on either side of the beam intercept (1±mu)/2 of a
    // constant-radiance upper sky.
    float halfSky=.5*transfer.z;
    float weight=halfSky+max(0.,sun.z)*(transfer.y-halfSky);
    vec2 ground=cloudGround(cloudFluxAt(relativeXY,weather.z));
    vec3 baseBeam=cloudBeam.rgb*(1.-slope);
    vec3 baseSky=cloudDiffuse.rgb*(1.+cloudDepth/16000.);
    vec3 up=baseBeam*(max(0.,sun.z)*.318309886*ground.x)+baseSky*ground.y;
    return beam*transfer.x+sky*weight+up*(transfer.z-weight);
}
#endif
