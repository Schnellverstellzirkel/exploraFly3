layout(binding=8) uniform usampler2D directory;
layout(binding=9) uniform usampler2D tiles;
float pageVisibility(vec3 p,vec3 n, float bias){
    if(dot(sunlight.xyz,n)<=0.)return 0.;
    vec2 q=vec2(dot(pageU,vec4(p,1.)),dot(pageV,vec4(p,1.)));
    ivec2 at=ivec2(floor(q));
    if(any(lessThan(at,ivec2(0)))||any(greaterThanEqual(at,textureSize(directory,0))))
        return beamVisibility(p,n,bias);
    uint id=texelFetch(directory,at,0).r;
    if(id==0u)return beamVisibility(p,n,bias);
    uint index=id-1u;
    vec2 page=vec2(index%uint(tile.x),index/uint(tile.x));
    float extent=tile.z+2.*tile.w;
    vec2 pixel=page*extent+tile.w+fract(q)*tile.z;
    vec2 f=fract(pixel-.5);
    // Centre the gather between texels. Weight with the original float
    // coordinate, independent of fixed-function subtexel precision.
    vec2 quad=floor(pixel-.5)+1.;
    // Convert the plane normal into the vertical displacement at a
    // neighbouring sample in the orthogonal, light-facing chart.
    vec3 slope=vec3(0.,0.,1.)-n*(sunlight.z/max(.035,dot(sunlight.xyz,n)));
    vec2 dz=vec2(dot(slope,pageU.xyz),dot(slope,pageV.xyz))/(tile.z*dot(pageU.xyz,pageU.xyz));
    // The penumbra depends on the distance along the sun ray. Estimate
    // this from all sixteen receiver-corrected samples. The render-side
    // apron keeps the four gathers continuous across unrelated pages.
    vec2 inv=1./(tile.xy*extent);
    vec4 occ[4],dist2[4];
    float weight=0.,blocker=0.;
    for(int i=0;i<4;i++){
        vec2 shift=vec2(i&1,i>>1)*2.-1.;
        vec4 x=vec4(0.,1.,1.,0.)+(shift.x-f.x);
        vec4 y=vec4(1.,1.,0.,0.)+(shift.y-f.y);
        uvec4 code=textureGather(tiles,(quad+shift)*inv);
        vec4 z=(vec4(code&65535u)*(1./65535.)-.375)*solarRange;
        vec4 delta=vec4((code>>16)&4095u)*(1./4095.);
        vec4 coverage=vec4(code>>28)*(1./16.);
        vec4 front=z-p.z-x*dz.x-y*dz.y;
        vec4 back=front+delta*delta*solarRange;
        vec4 a=smoothstep(vec4(.022),vec4(.044),front);
        vec4 b=smoothstep(vec4(.022),vec4(.044),back);
        occ[i]=mix(a,b,coverage);
        dist2[i]=x*x+y*y;
        vec4 near=max(vec4(0.),1.-.25*dist2[i]);
        blocker+=dot(near,mix(a*min(front,24.),b*min(back,24.),coverage));
        weight+=dot(near,occ[i]);
    }
    float pitch=tile.z*length(pageU.xyz);
    float radius=.00465*pitch*blocker/(max(.001,weight)*sunlight.z);
    // Compact radially symmetric quadratic. The second radial moment
    // of a uniform emitter disk is R^2/2. For this kernel it is r^2/4.
    float beta=1./min(4.,2.48+2.*radius*radius);
    vec2 total=vec2(0.);
    for(int i=0;i<4;i++){
        vec4 w=max(vec4(0.),1.-beta*dist2[i]);
        w*=w;
        total+=vec2(dot(w,occ[i]),dot(w,vec4(1.)));
    }
    return 1.-total.x/total.y;
}
float structureVisibility(vec3 p,vec3 n){
    return pageVisibility(p,n,.06);
}
