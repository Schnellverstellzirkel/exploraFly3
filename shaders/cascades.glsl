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
    vec2 side=vec2(0.);
    // Elevation constrains the fit on a near-vertical wall. Give vertical
    // residuals less weight to allow for ledges inside a survey cell.
    float impact=smoothstep(.20,.80,macro.z);
    vec3 metric=vec3(1.,1.,mix(.024,.046,impact));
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
            side=vec2(-axis.y,axis.x);
            hand=dot(side,delta.xy)<0.?-1.:1.;
        }
    }
    if(width==0.)return;
    float distance=sqrt(best);
    float rock=(1.-snow)*(1.-smoothstep(.94,1.,macro.z));
    float support=rock*(1.-smoothstep(8.,18.,footprint));
    if(support<=0.)return;
    float halo=1.-smoothstep(width,3.*width+4.,distance);
    float reach=1.-smoothstep(min(16.,2.*width+5.),min(20.,3.*width+8.),distance);
    if(reach<=0.)return;
    // Dense jets are weakly deflected. Suspended droplets travel
    // further, especially after an impact on an inclined terrace.
    // The projected veil stops within the 21 m atlas search margin.
    float crossWind=dot(side,breeze.xy)*inversesqrt(max(.01,dot(side,side)));
    float lod=log2(max(.01,7.5*footprint));
    vec2 air=(p.xy-breeze.zw+vec2(.31,.77)*p.z)*(1./256.);
    vec4 gust=textureLod(geologyLayers,air,lod-.35)-.5;
    float speed=clamp(crossWind*(1.+1.2*gust.a),-12.,12.);
    float fan=width*(1.+.69*impact);
    // Interpret each arc as a bundle of jets. They split on terraces
    // and spread over the bed. The wet halo stays on the rock.
    float x=distance*hand;
    float bend=speed*(.085-.053*impact);
    vec4 billows=textureLod(geologyLayers,
        vec2(x-bend,p.z+options.x*18.)/vec2(79.,353.),lod)-.5;
    float u=x-bend+fan*(billows.a*.76+billows.b*.48);
    float radius=fan*(.75+.76*billows.r);
    float span=.47*footprint+.55*fan;
    float core=clamp((radius+span-abs(u))/(2.*span),0.,1.)
              -clamp((span-radius-abs(u))/(2.*span),0.,1.);
    float edge=1.-smoothstep(.05*fan,2.4*fan,abs(u));
    float foam=core*(.65+1.5*billows.g+.91*billows.b)+.15*edge;
#ifndef MIRRORED
    if(footprint<3.) {
        vec4 jets=textureLod(geologyLayers,
            vec2(u+billows.r*.6,p.z+options.x*23.)/vec2(14.,106.),lod+2.6)-.5;
        float detail=1.-smoothstep(.45,3.,footprint);
        foam+=detail*edge*(1.9*jets.r+1.4*jets.b+.52*jets.a);
        vec3 slope=vec3(jets.r,jets.g,jets.b)*1.3;
        n=normalize(n+(slope-macro*dot(macro,slope))*(detail*edge*rock));
    }
#endif
    float plume=x-speed*(.31+.46*impact)+1.2*gust.g;
    float opacity=1.-smoothstep(.19*fan,2.8*fan+1.7,abs(plume));
    float cloud=clamp(.24+.54*gust.b+.41*gust.a,.02,.56);
    float veil=cloud*opacity*reach*(.54+.81*impact);
    float body=clamp(foam,0.,1.)*halo*smoothstep(-.86,-.13,macro.z);
    float coverage=support*mix(body,1.,veil);
    float film=halo*rock;
    color*=mix(vec3(1.),vec3(.30,.33,.36),film);
    wet=max(wet,film);
    // Air trapped in falling water spreads the direct reflection. A
    // saturated bare rock film remains glossy on either side of the flow.
    wet*=1.-.85*coverage;
    color=mix(color,vec3(.69,.75,.78),coverage);
}
