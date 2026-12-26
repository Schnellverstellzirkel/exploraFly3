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

vec3 bottomAlbedo(vec2 cell,vec3 ray,vec3 n,float mpp,float variance,inout float depth) {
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
    return mix(vec3(.12),albedo,weight);
}

vec3 waterColumn(vec2 cell,float level,WaterSite site,float nv,vec3 incoming,
                 vec3 ray,vec3 n,float mpp,float variance) {
    vec2 mass=waterMass(cell,level);
    float depth=depthAt(site);
    vec3 bed=bottomAlbedo(cell,ray,n,mpp,variance,depth);
    vec3 result=columnLight(mass.x,depth,nv,incoming,bed);
    if(mass.y<1.)result=mix(columnLight(openSea,depth,nv,incoming,bed),result,mass.y);
    return result;
}
