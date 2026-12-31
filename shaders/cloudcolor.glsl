#ifndef FLY_CLOUD_COLOR
#define FLY_CLOUD_COLOR
#if defined(CLOUD_VIEW_BINDING) || defined(PANORAMA)
// Broad Lambertian lower boundary per region, independent of observer
// height. The sea stays dark outside the survey and in empty tiles.
vec3 cloudAlbedoAt(vec2 tile){
    vec2 cell=(tile+.5)*4096.;
    vec2 uv=gridUv(grid,cell);
    const vec3 sea=vec3(.039,.059,.074);
    if(any(lessThan(uv,vec2(0.)))||any(greaterThan(uv,vec2(1.))))return sea;
    int reg=regionAt(cell);
    if(reg==DUNES)return vec3(.339,.231,.135);
    if(reg==CANYON)return vec3(.295,.194,.122);
    if(reg==TUNDRA)return vec3(.220,.245,.269);
    if(reg==SKYE)return vec3(.112,.149,.124);
    if(reg==OLDEN)return vec3(.144,.169,.146);
    if(reg==FJORD)return vec3(.167,.195,.196);
    return sea;
}

vec3 cloudGroundAlbedo(vec2 relativeXY){
    // Project the cloud-base Lambert kernel h²/[π(h²+r²)²] onto a
    // straight tile edge. Its exact half-plane integral is
    // (1+x/sqrt(x²+h²))/2. Approximate a corner as the product of
    // two marginals. Taper the far tails before changing neighbours.
    vec2 tile=(gridPoint(grid,relativeXY)+.5)/4096.;
    vec2 edge=floor(tile+.5);
    float scale=4096.*grid.eye.w/max(1.,weather.z);
    vec2 x=(tile-edge)*scale;
    float tail=min(5.,.5*scale);
    vec2 side=step(vec2(0.),x);
    vec2 weight=mix(.5+.5*x*inversesqrt(1.+x*x),side,smoothstep(.6*tail,tail,abs(x)));
    if(all(equal(side,weight)))return cloudAlbedoAt(edge-1.+side);
    vec3 south=mix(cloudAlbedoAt(edge-1.),cloudAlbedoAt(edge-vec2(0,1)),weight.x);
    vec3 north=mix(cloudAlbedoAt(edge-vec2(1,0)),cloudAlbedoAt(edge),weight.x);
    return mix(south,north,weight.y);
}
#endif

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
    vec3 flux=cloudFluxAt(relativeXY,weather.z);
    vec3 baseBeam=cloudBeam.rgb*(1.-slope);
    vec3 baseSky=cloudDiffuse.rgb*(1.+cloudDepth/16000.);
#if defined(CLOUD_VIEW_BINDING) || defined(PANORAMA)
    vec3 groundA=cloudGroundAlbedo(relativeXY);
    vec3 refl=groundA/(vec3(1.)-groundA*(1.-flux.y));
    vec3 up=baseBeam*(max(0.,sun.z)*.318309886*(flux.x+flux.z)*refl)+baseSky*(flux.y*refl);
#else
    vec2 ground=cloudGround(flux);
    vec3 up=baseBeam*(max(0.,sun.z)*.318309886*ground.x)+baseSky*ground.y;
#endif
    return beam*transfer.x+sky*weight+up*(transfer.z-weight);
}
#endif
