#ifndef EXPLORA_QUARRY
#define EXPLORA_QUARRY
// The B byte of the 160 m survey directory addresses two independent
// charts. The first is a premultiplied 10 m mineral spectrum and coverage.
// The second carries local relief and distances to graded work tracks.
vec4 quarrySurvey(vec2 xy,float footprint,out vec2 uv){
    uv=vec2(0.);
#ifdef FLY_PLOTS_CONTROL
    return vec4(0.);
#else
    ivec2 size=textureSize(plotsAtlas,0);
    if(size.y<=plotHeight)return vec4(0.);
    vec2 tile=xy*(1./160.);
    ivec2 cell=ivec2(tile);
    int id=int(round(texelFetch(plotsAtlas,cell+ivec2(0,plotHeight),0).b*255.))-1;
    if(id<0 || id>=36)return vec4(0.);
    vec2 local=tile-vec2(cell);
    vec2 invSize=1./vec2(size);
    vec2 page=vec2(258+20*id,plotHeight+10)+16.*local;
    vec4 field=textureLod(plotsAtlas,page*invSize,log2(clamp(.05*footprint,1.,2.)));
    uv=(vec2(260+72*(id%12),plotHeight+44+72*(id/12))+64.*local)*invSize;
    field*=1.-smoothstep(15.,36.,footprint);
    return field;
#endif
}

void quarrySurface(vec4 field,vec2 uv,vec3 p,vec3 macro,float footprint,
                   inout Geology g,inout vec2 response,inout float stand){
    float weight=field.a*(1.-g.snow);
    if(weight<=.001)return;
    vec3 fill=.28*field.rgb/max(.001,field.a);
    vec3 slope=vec3(0.);
    float loose=0.;
    if(footprint<15.){
        vec4 yard=textureLod(plotsAtlas,uv,log2(clamp(.28*footprint,1.,4.)));
        float visible=1.-smoothstep(5.,15.,footprint);
        float relief=(yard.a-.54)*visible;
        // The lower half of B describes graded work pads. A strong local
        // gradient or rough lidar return indicates a loose spoil bank.
        float pad=min(1.,2.*yard.b)*visible;
        loose=visible*(1.-pad)*smoothstep(.012,.24,1.-macro.z+.42*abs(relief));
        fill=mix(fill,vec3(.123,.113,.095),.29*pad);
        fill*=1.+.86*relief-.15*loose;
        if(footprint<5.){
            float road=0.;
            float drift=0.;
            float wear=1.;
#ifndef MIRRORED
            float lod=log2(max(.01,1024.*footprint));
            vec2 m=p.xy-20480.;
            vec4 speck=textureLod(stone,m/64.+relief*.026,lod-6.)-vec4(130,127,126,147)/255.;
            float fade=1.-smoothstep(.75,5.,footprint);
            drift=(speck.a+.46*speck.b)*fade;
            wear=clamp(.81+drift+1.31*speck.b,.16,1.);
            fill*=1.+fade*(.53*speck.b+.19*speck.a);
#endif
            if(yard.b>.55){
                // Filter the vector to the centreline before taking its
                // magnitude. Approaches widen into the graded work pads.
                float support=2.*yard.b-1.;
                vec2 offset=(yard.rg-.5)*14./support;
                float d=length(offset);
                float edge=.61*footprint;
                road=(1.-smoothstep(1.55-edge,3.33+edge,d+1.41*drift))*smoothstep(.10,.73,support);
                road*=(1.-smoothstep(1.,5.,footprint))*smoothstep(.85,.96,macro.z);
                if(road>0.){
                    float gap=min(villageClearance(OLDEN,p.xy),laneClearance(OLDEN,p.xy));
                    road*=smoothstep(.1,2.,gap);
                    // Wet fines collect in depressions made by loaded
                    // tyres. Include pixel variance before resolving the
                    // two ruts and their raised edges across the track.
                    float inv=inversesqrt(.17*.17+footprint*footprint/12.);
                    float x=(d-1.11+.43*drift)*inv;
                    float tyre=.17*inv*exp2(-.721348*x*x)*(1.-smoothstep(.45,1.4,footprint));
                    tyre*=smoothstep(.59,.94,support);
                    vec3 compact=mix(fill,vec3(.204,.180,.138),.71*wear);
                    compact*=1.-vec3(.33,.39,.45)*tyre*(1.16-.58*wear);
                    slope.xy-=offset*(road*tyre*x*.16);
                    fill=mix(fill,compact,road);
                }
            }
#ifndef MIRRORED
            // Compact surfaces retain fine grit but suppress coarse talus.
            float grit=(.21+.26*loose-.11*pad)*(1.-.62*road)*fade;
            vec4 stones=textureLod(geologyBlocks,(m+speck.rg*.92)/21.,lod-log2(21.));
            slope.xy+=(stones.rg*2.-1.)*grit;
            float b=stones.b*(255./128.);
            fill*=1.+(b*b-1.)*grit;
            if(footprint<.47){
                float fine=(.31+.20*loose-.12*road)*(1.-smoothstep(.046,.47,footprint));
                vec4 gravel=textureLod(geologyBlocks,(m.yx+.13*stones.gr)/4.3,lod-log2(4.3));
                slope.xy+=(gravel.gr*2.-1.)*fine;
                float chip=gravel.b*(255./128.);
                fill*=1.+(chip*chip-1.)*fine;
            }
#endif
        }
    }
    vec3 normal=normalize(macro+slope-macro*dot(macro,slope));
    g.normal=normalize(mix(g.normal,normal,weight));
    g.albedo=mix(g.albedo,clamp(fill,.013,.38),weight);
    g.specular*=1.-weight;
    response=mix(response,vec2(1.)-loose*vec2(.064,.12),weight);
    stand*=1.-weight;
}
#endif
