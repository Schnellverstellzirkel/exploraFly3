float fresnelWater(float cosine) {
    // Air to freshwater, averaged polarizations.
    const float eta2=16./9.;
    float c=clamp(cosine,0.,1.);
    float u=c*inversesqrt(eta2-1.+c*c);
    vec2 v=u*vec2(1.,eta2);
    vec2 r=(1.-v)/(1.+v);
    return .5*dot(r,r);
}

// Downwelling irradiance divided by pi. For a uniform sky, the integral
// of 2 cos(theta) (1 - Fresnel) over the incident cosines is .933542.
vec3 waterIrradiance(vec3 skyFlux,vec3 beam,out float directShare) {
    vec3 directIn=beam*max(0.,sun.z)*(1.-fresnelWater(sun.z))/pi;
    vec3 incoming=.933542*skyFlux+directIn;
    float directLum=dot(directIn,vec3(.2126,.7152,.0722));
    float totalLum=dot(incoming,vec3(.2126,.7152,.0722));
    directShare=directLum/max(totalLum,1.e-6);
    return incoming;
}

// Return the path length relative to vertical, after Snell refraction.
// At n = 4/3 the longest path is 1.512 times the depth.
float refractedPath(float c) {
    return inversesqrt(7./16.+(9./16.)*c*c);
}

vec3 columnLight(float row,float h,vec3 incoming,vec3 floorAlbedo) {
    float x=clamp(log2(1.+16.*h)/12.,0.,1.);
    vec2 uv=vec2((x*63.+.5)/64.,(row+.5)/waterRows);
    vec4 white=textureLod(waterOptics,uv,0.);
    vec4 red=textureLod(waterOptics,uv+vec2(0.,32./waterRows),0.);
    vec4 blue=textureLod(waterOptics,uv+vec2(0.,64./waterRows),0.);
    vec3 result=white.rgb*incoming.g+red.rgb*(incoming.r-incoming.g)+blue.rgb*(incoming.b-incoming.g);
    // Include a second bounce in shallow water. Expanding around the
    // mean bed albedo keeps all three channels in the response pages.
    const float bounce=1.7*16./(9.*pi)*(1.-1.7*.12/pi);
    vec3 d=vec3(white.w,red.w,blue.w)*(floorAlbedo-.12);
    return result+d*(1.+bounce*d)*incoming;
}

// Rows are logarithmic in mass concentration within each suspension
// family. The open ocean, alpine, glacial, humic and detrital scenarios
// use representative mass loadings 0.12, 0.5, 2, 0.48 and 50 g/m³.
const float openSea=8.+7.*(log(.12/.06)/log(3./.06));
const float alpine=7.*(log(.5/.16)/log(8./.16));
const float glacial=7.*(log(2./.16)/log(8./.16));
const float humic=16.+7.*(log(.48/.12)/log(1.2/.12));
const float clay=24.+7.*(log(50./3.)/log(90./3.));

vec2 waterMass(vec2 cell,float level,float marine){
    int region=regionAt(cell);
    if(level>0.)return vec2(region==SKYE?humic:region==TUNDRA?glacial:alpine,1.);
    float nearLand=1.-marine;
    if(nearLand<=0.)return vec2(openSea,1.);
    return vec2(region==CANYON?clay:glacial,nearLand);
}

// Optical clarity [0.08, 1.0] from suspension family and open-sea dilution.
float waterClarity(vec2 mass) {
    float c;
    if(mass.x<8.)c=mix(1.,.26,smoothstep(1.5,5.5,mass.x));
    else if(mass.x<16.)c=1.;
    else if(mass.x<24.)c=.58;
    else c=.08;
    return mix(1.,c,mass.y);
}

#ifdef WATER_CAUSTICS
// Evaluate curvature on the illuminated patch, with the same phases,
// advection and local wave response as the visible water. In a narrow
// band the least-squares estimate of -Laplacian(h) from h is k² h,
// where k² is the ratio of mean slope power to mean height power.
float shallowCaustics(vec2 cell,vec2 path,float depth,float radius,
                      vec2 mass,vec2 gain,float directShare) {
    if(depth<=.05||depth>=14.||radius>=1.15||directShare<=.02||sun.z<=.03)return 1.;
    float clarity=waterClarity(mass);
    float beam=directShare*clarity*smoothstep(.03,.24,sun.z)
              *exp(-depth/mix(1.8,9.8,clarity))*(1.-smoothstep(9.2,14.,depth));
    if(beam<.01)return 1.;
    float secant=refractedPath(sun.z);
    vec2 p=relativeXY(grid,cell)+depth*(path+.75*sun.xy*secant);
    // Small-slope Snell displacement at normal incidence is
    // (1 - 1/n)*depth*grad(h). Allow for oblique sun and the transmitted
    // footprint, including defocus from the finite solar disc.
    float lengthScale=depth*(1.-.75*sun.z*secant);
    float footprint=sqrt(radius*radius+.00465*.00465*depth*depth);
    vec2 rms=bandHeightRms.yz;
    vec2 power=vec2(waterBands[1].w,waterBands[2].w);
    vec2 amplitude=gain*power*(lengthScale/rms);
    amplitude*=1.-smoothstep(vec2(.21,.036),vec2(1.15,.20),vec2(footprint));
    float variance=dot(amplitude,amplitude);
    if(variance<.0001)return 1.;
    vec2 lod=log2(max(vec2(.01),footprint*vec2(128./36.,128./6.)));
    float a=waveHeight(sea,1,p,lod.x)/rms.x;
    float b=amplitude.y>0.?waveHeight(sea,2,p,lod.y)/rms.y:0.;
    // Positive continuation of the linear flux change. Cap compression
    // before ray crossings and remove the log-normal mean in the
    // unfiltered Gaussian limit.
    float scale=inversesqrt(1.+variance/.29);
    float delta=scale*(dot(amplitude,vec2(a,b))-.5*scale*variance);
    return 1.+beam*(exp(clamp(delta,-1.3,1.45))-1.);
}
#endif

vec3 bottomAlbedo(vec2 cell,vec3 ray,vec3 n,float mpp,float variance,vec2 mass,
                  vec2 gain,float directShare,inout float depth) {
    // At 96 m the strongest remaining derivative with respect to bed
    // albedo across the active media is below .0003.
    if(depth>=96.)return vec3(.12);
    vec3 transmitted=refract(ray,n,.75);
    vec2 path=transmitted.xy/max(.25,-transmitted.z);
    vec2 p=cell+depth*path/grid.eye.w;
    float z=depthAt(basinAt(p));
    // A secant step solves d = bed(p + d * path) exactly on a plane.
    // Bound the descent for rays travelling almost parallel to the bed.
    float projected=depth*depth/max(.001,max(.25*depth,2.*depth-z));
    float weight=1.-smoothstep(48.,96.,depth);
    depth=mix(depth,projected,weight);
    vec2 xy=cell*grid.eye.w+depth*path;
    float span=48.;
    // The refracted footprint also grows as unresolved surface normals
    // spread the transmitted ray over the bed.
    float radius=sqrt(mpp*mpp+.0625*depth*depth*variance);
    float lod=log2(max(.01,1024.*radius/span));
    float value=irregular(xy/span,lod).b*(255./128.);
    vec3 albedo=clamp(vec3(.132,.12,.102)*(value*value),.045,.195);
#ifdef WATER_CAUSTICS
    float focus=shallowCaustics(cell,path,depth,radius,mass,gain,directShare);
    albedo=clamp(albedo*focus,vec3(.018),vec3(.58));
#endif
    return mix(vec3(.12),albedo,weight);
}

vec3 waterColumn(vec2 cell,vec2 mass,WaterSite site,float nv,vec3 incoming,
                 vec3 ray,vec3 n,float mpp,float variance,vec2 gain,float directShare) {
    float depth=depthAt(site);
    vec3 bed=bottomAlbedo(cell,ray,n,mpp,variance,mass,gain,directShare,depth);
    // Diffuse rays keep their angular distribution even when a cloud or
    // mountain blocks the sun. Average their refracted secant with the
    // same transmitted sky weights as waterIrradiance.
    float down=mix(1.192886,refractedPath(max(0.,sun.z)),directShare);
    float h=depth*(down+1.4*refractedPath(nv))/2.4;
    vec3 result=columnLight(mass.x,h,incoming,bed);
    if(mass.y<1.)result=mix(columnLight(openSea,h,incoming,bed),result,mass.y);
    return result;
}

vec3 waterColumn(vec2 cell,float level,WaterSite site,float nv,vec3 incoming,
                 vec3 ray,vec3 n,float mpp,float variance,float directShare) {
    vec2 mass=waterMass(cell,level,marineFraction(cell,level));
    return waterColumn(cell,mass,site,nv,incoming,ray,n,mpp,variance,vec2(0.),directShare);
}
