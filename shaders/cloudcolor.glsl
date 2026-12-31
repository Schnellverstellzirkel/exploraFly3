#ifndef FLY_CLOUD_COLOR
#define FLY_CLOUD_COLOR
#if defined(CLOUD_VIEW_BINDING) || defined(PANORAMA)
// Hemispherical ground/water/snow spectral albedo seen by a cloud base over a
// multi-kilometre footprint. Uses existing region, map-edge and altitude cues
// with smooth spatial variation and zero extra texture fetches.
vec3 cloudRegionAlbedo(int reg,float patchVar,float highAlpine){
    if(reg==DUNES)return mix(vec3(.330,.224,.128),vec3(.385,.258,.140),patchVar);
    if(reg==CANYON)return mix(vec3(.285,.186,.116),vec3(.330,.216,.132),patchVar);
    if(reg==TUNDRA){
        float glacier=clamp(.32+.42*patchVar+.30*highAlpine,0.,1.);
        return mix(vec3(.126,.148,.172),vec3(.345,.380,.422),glacier);
    }
    if(reg==SKYE)return mix(vec3(.112,.162,.192),vec3(.148,.192,.152),patchVar);
    if(reg==OLDEN){
        vec3 valley=mix(vec3(.118,.188,.212),vec3(.162,.214,.138),patchVar);
        return mix(valley,vec3(.305,.340,.378),highAlpine*.55);
    }
    // FJORD: cool glacial turquoise-slate water/fjords rising into bright alpine snowfields.
    float snow=clamp(.10+.26*patchVar+.64*highAlpine,0.,1.);
    return mix(vec3(.108,.174,.214),vec3(.355,.390,.432),snow);
}

vec3 cloudGroundAlbedo(vec2 relativeXY){
    vec2 cell=gridPoint(grid,relativeXY);
    vec2 uvMap=gridUv(grid,cell);
    float landMask=smoothstep(-0.06,0.05,min(min(uvMap.x,1.-uvMap.x),min(uvMap.y,1.-uvMap.y)));
    const vec3 oceanAlbedo=vec3(.102,.150,.188);
    if(landMask<=0.)return oceanAlbedo;
    // Smooth multi-kilometre spatial patchiness anchored in world coordinates.
    vec2 q=cell*(1./1600.);
    float patchVar=.5+.28*sin(q.x*1.7+sin(q.y*1.3))+.22*cos(q.y*1.9-cos(q.x*1.1));
    patchVar=clamp(patchVar,0.,1.);
    float highAlpine=smoothstep(320.,1350.,grid.eye.z);
    // 4-point hemispherical footprint average (6.4 km span) across tile boundaries.
    vec2 span=vec2(320.);
    vec3 land=.25*(cloudRegionAlbedo(regionAt(cell+vec2(-span.x,-span.y)),patchVar,highAlpine)
                  +cloudRegionAlbedo(regionAt(cell+vec2( span.x,-span.y)),patchVar,highAlpine)
                  +cloudRegionAlbedo(regionAt(cell+vec2(-span.x, span.y)),patchVar,highAlpine)
                  +cloudRegionAlbedo(regionAt(cell+vec2( span.x, span.y)),patchVar,highAlpine));
    return mix(oceanAlbedo,land,landMask);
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
