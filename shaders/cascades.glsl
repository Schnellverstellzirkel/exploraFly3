// Sparse 3-D stream segments from the same 10 m terrain as the receiving
// wall. The two 256² page tables, 6² local masks and quantized segments
// share one 512² layer. Layout and hydrology in research/uplands.
vec4 cascadeNode(ivec2 pos,int layer) {
    vec4 raw=round(texelFetch(grassScan,ivec3(pos,layer),0)*255.);
    float width=floor(raw.w*.125);
    return vec4(raw.xy-48.,raw.z+256.*(raw.w-width*8.),width*(1./6.));
}

void cascade(int region,vec3 p,vec3 macro,float footprint,float snow,
             inout vec3 color,inout vec3 n,inout float wet){
    // Two pasture layers, optionally two dunes, then this field, then
    // at most one canyon layer. This path always includes the field.
    int layer=textureSize(grassScan,0).z>=5?4:2;
    ivec2 tile=min(ivec2(255),ivec2(p.xy*(1./160.)));
    uint header=packUnorm4x8(texelFetch(grassScan,ivec3(tile.x+region*256,tile.y,layer),0));
    if(header==0u)return;
    vec3 local=vec3(p.xy-160.*vec2(tile),p.z);
    ivec2 cell=clamp(ivec2(local.xy*(6./160.)),ivec2(0),ivec2(5));
    int offset=44*(int(header>>16)-1)+cell.y*6+cell.x;
    uint mask=packUnorm4x8(texelFetch(grassScan,ivec3(offset&511,256+(offset>>9),layer),0));
    if(mask==0u)return;
    float best=400.,width=0.,hand=0.;
    // Elevation constrains the fit on a near-vertical wall. Give vertical
    // residuals less weight to allow for ledges inside a survey cell.
    const vec3 metric=vec3(1.,1.,.036);
    while(mask!=0u) {
        int base=int(header&65535u)+findLSB(mask);
        mask&=mask-1u;
        int i=262142-2*base;
        ivec2 addr=ivec2(i&511,i>>9);
        vec4 a=cascadeNode(addr,layer),b=cascadeNode(addr+ivec2(1,0),layer);
        vec3 axis=(b.xyz-a.xyz)*metric;
        vec3 delta=(local-a.xyz)*metric;
        float t=clamp(dot(axis,delta)/max(.01,dot(axis,axis)),0.,1.);
        vec3 r=delta-axis*t;
        float d2=dot(r,r);
        if(d2<best) {
            best=d2;
            width=mix(a.w,b.w,t);
            hand=sign(axis.x*delta.y-axis.y*delta.x);
        }
    }
    if(width==0.)return;
    float distance=sqrt(best);
    float rock=(1.-snow)*(1.-smoothstep(.94,1.,macro.z));
    float spray=rock*(1.-smoothstep(width,min(20.,3.*width+4.),distance));
    if(spray<=0.)return;
    color*=mix(vec3(1.),vec3(.30,.33,.36),spray);
    wet=max(wet,spray);
    float impact=smoothstep(.22,.80,macro.z);
    float fan=width*(1.+.96*impact);
    // Interpret each arc as a bundle of jets. They split on terraces and
    // spread over the bed. The wet halo stays fixed while suspended foam
    // moves down the wall in the transverse chart of the stream.
    float x=distance*hand;
    float lod=log2(max(.01,7.5*footprint));
    vec4 billows=textureLod(geologyLayers,
        vec2(x,p.z+options.x*18.)/vec2(79.,353.),lod)-.5;
    float u=x+fan*(billows.a*.76+billows.b*.48);
    float radius=fan*(.75+.76*billows.r);
    float span=.47*footprint+.55*fan;
    float core=clamp((radius+span-abs(u))/(2.*span),0.,1.)
              -clamp((span-radius-abs(u))/(2.*span),0.,1.);
    float mist=1.-smoothstep(.05*fan,2.4*fan,abs(u));
    float foam=core*(.65+1.5*billows.g+.91*billows.b)+.15*mist;
#ifndef MIRRORED
    if(footprint<3.) {
        vec4 jets=textureLod(geologyLayers,
            vec2(u+billows.r*.6,p.z+options.x*23.)/vec2(14.,106.),lod+2.6)-.5;
        float detail=1.-smoothstep(.45,3.,footprint);
        foam+=detail*mist*(1.9*jets.r+1.4*jets.b+.52*jets.a);
        vec3 slope=vec3(jets.r,jets.g,jets.b)*1.3;
        n=normalize(n+(slope-macro*dot(macro,slope))*(detail*mist*rock));
    }
#endif
    float coverage=clamp(foam,0.,1.)*spray*(1.-smoothstep(8.,18.,footprint));
    // Air trapped in falling water spreads the direct reflection. A
    // saturated bare rock film remains glossy on either side of the flow.
    wet*=1.-.85*coverage;
    color=mix(color,vec3(.69,.75,.78),coverage);
}
