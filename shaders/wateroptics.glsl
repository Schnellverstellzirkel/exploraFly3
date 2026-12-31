// Return the path length relative to vertical, after Snell refraction.
// At n = 4/3 the longest path is 1.512 times the depth.
float refractedPath(float c) {
    return inversesqrt(7./16.+(9./16.)*c*c);
}

vec3 columnLight(float row, float depth, float nv, vec3 incoming, vec3 floorAlbedo){
    float h=depth*(refractedPath(max(0.,sun.z))+1.4*refractedPath(nv))/2.4;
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

vec2 waterMass(vec2 cell,float level){
    int region=regionAt(cell);
    if(level>0.)return vec2(region==SKYE?humic:region==TUNDRA?glacial:alpine,1.);
    if(region!=OLDEN && region!=CANYON && region!=TUNDRA)return vec2(openSea,1.);
    // Follow terrain generation's superellipse. The local suspension
    // dilutes into seawater over the artificial continental shelf.
    vec2 xy=(fract(cell/4096.)-.5)*40960.;
    float margin=20480.-sqrt(sqrt(dot(xy*xy,xy*xy)));
    vec2 uv=gridUv(grid,cell);
    float nearLand=smoothstep(350.,9800.,margin);
    if(any(lessThan(uv,vec2(0)))||any(greaterThan(uv,vec2(1))))nearLand=0.;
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

// Camera-invariant anchor-split periodic wave phase in [0, 2*pi).
float causticPhase(vec2 anchor,vec2 localM,vec2 kPerMeter,float tShift) {
    vec2 s=grid.eye.w*kPerMeter;
    vec2 sHi=floor(s*64.+.5)*(1./64.);
    vec2 sLo=s-sHi;
    float p=fract(anchor.x*sHi.x)+fract(anchor.y*sHi.y)
           +dot(anchor,sLo)+dot(localM,kPerMeter)+tShift;
    return fract(p)*6.28318530718;
}

// Fast band-limited, energy-conserving dual-layer refracted solar caustics on
// sunlit shallow seabeds (zero texture fetches, Snell-projected along sun ray).
vec3 shallowCaustics(vec2 cell,vec2 path,float depth,float radius,vec2 mass,float directShare) {
    if(depth<=.05||depth>=14.||directShare<=.02||sun.z<=.03)return vec3(1.);
    float aa1=1.-smoothstep(.40,1.85,radius);
    if(aa1<=0.)return vec3(1.);
    float clarity=waterClarity(mass);
    float depthEnv=smoothstep(.05,.40,depth)*exp(-depth/mix(1.8,9.8,clarity))
                  *(1.-smoothstep(9.2,14.,depth));
    float strength=2.65*depthEnv*clarity*directShare*smoothstep(.04,.20,sun.z);
    if(strength<=.01)return vec3(1.);

    // Project bed point back up to the refracting water surface along Snell ray.
    vec2 localM=(cell-grid.anchor.xy)*grid.eye.w+depth*(path+.75*sun.xy*refractedPath(sun.z));
    vec2 anchor=grid.anchor.xy;
    float t=options.x;

    // Layer 1 (~3.7 m swell-ripple caustic web) + cross-wave warp.
    float u1=causticPhase(anchor,localM,vec2(.26,.075),-.16*t);
    float v1=causticPhase(anchor,localM,vec2(-.085,.245),.13*t);
    float w1=causticPhase(anchor,localM,vec2(.16,-.14),.10*t);
    float c1=abs(sin(u1+.52*sin(v1+.35*sin(w1)))+cos(v1+.52*cos(u1-.35*cos(w1))));
    float t1=max(0.,1.-.85*c1);
    float f1=mix(.252,t1*t1*t1,aa1);

    // Layer 2 (~1.85 m rotated secondary focus), skipped when band-limited out.
    float aa2=1.-smoothstep(.18,.92,radius);
    float f2=.227;
    if(aa2>0.) {
        float u2=causticPhase(anchor,localM,vec2(.37,.39),.22*t);
        float v2=causticPhase(anchor,localM,vec2(-.41,.33),-.19*t);
        float c2=abs(sin(u2+.46*cos(v2-.30*sin(w1)))+cos(v2+.46*sin(u2+.30*cos(w1))));
        float t2=max(0.,1.-.85*c2);
        f2=mix(.227,t2*t2*t2,aa2);
    }

    // Energy-conserving caustic modulation (mean == 0.3323 at every altitude).
    float delta=.55*f1+.45*f2+1.6*(f1*f2)-.3323;
    // Subtle chromatic refractive dispersion tint (warm solar crests, cool troughs).
    vec3 chroma=vec3(1.06,1.01,.93);
    return clamp(1.+strength*delta*chroma,vec3(.30),vec3(3.8));
}

vec3 bottomAlbedo(vec2 cell,vec3 ray,vec3 n,float mpp,float variance,vec2 mass,float directShare,inout float depth) {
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
    if(directShare>.02&&depth>.05&&depth<14.) {
        albedo=clamp(albedo*shallowCaustics(cell,path,depth,radius,mass,directShare),vec3(.018),vec3(.58));
    }
    return mix(vec3(.12),albedo,weight);
}

vec3 waterColumn(vec2 cell,float level,WaterSite site,float nv,vec3 incoming,
                 vec3 ray,vec3 n,float mpp,float variance,float directShare) {
    vec2 mass=waterMass(cell,level);
    float depth=depthAt(site);
    vec3 bed=bottomAlbedo(cell,ray,n,mpp,variance,mass,directShare,depth);
    vec3 result=columnLight(mass.x,depth,nv,incoming,bed);
    if(mass.y<1.)result=mix(columnLight(openSea,depth,nv,incoming,bed),result,mass.y);
    return result;
}

vec3 waterColumn(vec2 cell,float level,WaterSite site,float nv,vec3 incoming,
                 vec3 ray,vec3 n,float mpp,float variance) {
    return waterColumn(cell,level,site,nv,incoming,ray,n,mpp,variance,0.);
}
