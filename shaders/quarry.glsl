#ifndef EXPLORA_QUARRY
#define EXPLORA_QUARRY
// The 160 m survey pages store premultiplied 10 m mineral spectra.
// Each page also indexes a 4x4 grid of optional work surface charts.
vec4 quarrySurvey(vec2 xy,float footprint,out int chart,out float regrowth){
    regrowth=0.;
    chart=-1;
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
    if(field.a<=.001)return vec4(0.);
    // Area and mineral coverage have a common footprint. The two
    // reflectance coordinates preserve luminance and red-blue contrast.
    float site=field.a;
    vec2 ends=field.rg*(.28/site);
    field=vec4(ends,0.,field.b);
    if(footprint<12.){
        vec2 sub=4.*local;
        ivec2 at=ivec2(256+4*id,plotHeight+28)+ivec2(sub);
        int k=int(round(texelFetch(plotsAtlas,at,0).r*255.))-1;
        float area=0.;
        if(k>=0 && k<180){
            chart=k;
            // Alpha shares storage with the page table. Read only the
            // native level here. The next filter footprint is already
            // integrated in the 10 m primary colour survey.
            vec2 origin=vec2(18*(k%14)+1,plotHeight+9+18*(k/14));
            area=textureLod(plotsAtlas,(origin+16.*fract(sub))*invSize,0.).a;
        }
        field.a=mix(area,field.a,smoothstep(1.47,8.,footprint));
        field.z=min(1.,area/max(.001,field.a));
    }
    float horizon=1.-smoothstep(15.,36.,footprint);
    field.a*=horizon;
    // The part of the unmined remainder that has recolonised is
    // short ground cover, including on the steep face of a stockpile.
    regrowth=max(0.,site*horizon-field.a)/max(.001,1.-field.a);
    return field;
#endif
}

void quarrySurface(vec4 sampleData,int chart,vec3 p,vec3 macro,float footprint,
                   inout Geology g,inout vec2 response,inout float stand){
    // Reconstruct the local chart and the third colour only where
    // exposed mineral is actually visible.
    vec4 field=vec4(sampleData.x,.5*(sampleData.x+sampleData.y)+.008,sampleData.yw);
    float weight=field.a*(1.-g.snow);
    if(weight<=.001)return;
    vec3 fill=field.rgb;
    vec3 normal=macro;
    vec3 slope=vec3(0.);
    float loose=0.;
    if(sampleData.z>0.){
        int id=chart;
        vec2 invSize=1./vec2(textureSize(plotsAtlas,0));
        vec2 origin=vec2(256+20*(id%43),plotHeight+32+20*(id/43));
        vec2 xy=fract(p.xy*(1./40.));
        vec2 station=(origin+2.+16.*xy)*invSize;
        vec4 yard=textureLod(plotsAtlas,station,log2(clamp(.28*footprint,1.,2.)));
        float visible=1.-smoothstep(4.,12.,footprint);
        float relief=(yard.a-.54)*visible;
        float pad=min(1.,2.*yard.b)*visible;
        loose=visible*(1.-pad)*smoothstep(.012,.24,1.-macro.z+.42*abs(relief));
        float loader=0.,sweep=0.;
#ifndef MIRRORED
        if(footprint<2.6){
            // Normals from half-metre DTM samples preserve the bench
            // breaks lost to smoothing on the 2.5 m surface lattice.
            vec2 bank=vec2(257+24*(id%36),plotHeight+133+24*(id/36));
            vec2 patchUv=(bank+22.*xy)*invSize;
            vec4 cut=textureLod(plotsAtlas,patchUv,0.);
            vec2 n=(cut.rg*255.-128.)*(1./127.);
            vec3 face=vec3(n,sqrt(max(.001,1.-dot(n,n))));
            float fine=1.-smoothstep(.67,2.6,footprint);
            normal=normalize(mix(macro,face,fine*smoothstep(.55,.93,dot(face,macro))));
            // In the lower half of A, scatter around the measured
            // surface separates angular debris from graded fines.
            float chips=max(0.,1.-2.*cut.a);
            loose=mix(loose,chips,fine*.78);
            float support=max(0.,2.*cut.a-1.);
            loader=smoothstep(.10,.71,support)*fine;
            sweep=(cut.b-.5)*8./max(.09,support);
        }
#endif
        fill=mix(fill,vec3(.123,.113,.095),.14*pad);
        fill=mix(fill,vec3(.097,.100,.102),.36*loose);
        fill*=1.+(.67+.34*pad)*relief-.11*loose;
        if(footprint<5.){
            float drift=0.,wear=1.;
#ifndef MIRRORED
            float lod=log2(max(.01,1024.*footprint));
            vec2 m=p.xy-20480.;
            // Average over at least half a metre. Cracks in individual
            // stones should not deflect the path of a whole vehicle.
            vec4 speck=textureLod(stone,m/64.+relief*.026,max(3.,lod-6.))-vec4(130,127,126,147)/255.;
            float fade=1.-smoothstep(.75,5.,footprint);
            drift=(speck.a+.46*speck.b)*fade;
            wear=clamp(.74+.9*drift+1.54*speck.b,.12,1.);
            fill*=1.+fade*(.48*speck.b+.15*speck.a);
#endif
            // Filter the premultiplied vector to the centreline
            // before measuring the distance of each wheel pair.
            float support=max(0.,2.*yard.b-1.);
            vec2 offset=(yard.rg-.5)*14./max(.10,support);
            float d=length(offset+vec2(.38,-.51)*drift);
            float edge=.61*footprint;
            float road=(1.-smoothstep(1.40-edge,4.+edge,d+1.52*drift))
                       *smoothstep(.10,.73,support);
            road*=(1.-smoothstep(1.,5.,footprint))*smoothstep(.85,.96,macro.z);
            if(road+loader>0.){
                float gap=min(villageClearance(OLDEN,p.xy),laneClearance(OLDEN,p.xy));
                float free=smoothstep(.1,2.,gap);
                road*=free;
                loader*=free*(1.-smoothstep(.12,.86,road));
                // Moist fines collect in depressions made by loaded
                // tyres. Include pixel variance before resolving them.
                float sigma=.155+.142*wear;
                float inv=inversesqrt(sigma*sigma+footprint*footprint/12.);
                float x=(d-1.11+.34*drift)*inv;
                float tyre=sigma*inv*exp2(-.721348*x*x)*(1.-smoothstep(.51,1.6,footprint));
                tyre*=smoothstep(.60,.95,support);
                float fresh=1.-smoothstep(-.38,.26,drift+relief+.35*wear);
                vec3 compact=mix(fill,vec3(.204,.180,.138),.67*wear);
                compact*=1.-vec3(.35,.39,.45)*tyre*(.35+.70*fresh);
                slope.xy-=offset*(road*tyre*x*.16);
                fill=mix(fill,compact,road);
                // Short curved passes leave less continuous marks than
                // the main haul road. Grain reappears between passes.
                float r=abs(sweep+.82*drift);
                float dust=1.-smoothstep(1.02-edge,2.1+edge,r+.61*drift);
                float u=(r-.97)*inv;
                float tread=.19*inv*exp2(-.721348*u*u);
                float scar=dust*(.012+.16*wear)-tread*(.16+.38*fresh);
                fill*=1.+loader*scar;
            }
#ifndef MIRRORED
            // Compact surfaces retain fine grit but suppress coarse talus.
            float grit=(.13+.39*loose-.08*pad)*(1.-.62*road)*fade;
            vec4 stones=talusSample((m+speck.rg*.72)/21.,lod-log2(21.));
            // The same relief that tilts a stone determines whether it
            // projects above the soil. Broaden the transition as the
            // footprint covers more stones, then integrate the survey.
            if(weight<.999 && footprint<1.6){
                float crest=.65*(stones.a-.5)+.6*speck.b+.34*speck.a;
                float rank=smoothstep(-.19,.19,-crest);
                float edge=.23+.27*smoothstep(.03,1.3,footprint);
                float stony=rankCover(weight,rank,edge);
                weight=mix(stony,weight,.22+.78*smoothstep(.21,1.6,footprint));
            }
            slope.xy+=(stones.rg*2.-1.)*grit;
            float b=stones.b*(255./128.);
            fill*=1.+(b*b-1.)*grit;
            if(footprint<.47){
                float fine=(.25+.41*loose-.12*road)*(1.-smoothstep(.046,.47,footprint));
                vec4 gravel=talusSample((m.yx+.13*stones.gr)/4.3,lod-log2(4.3));
                slope.xy+=(gravel.gr*2.-1.)*fine;
                float chip=gravel.b*(255./128.);
                fill*=1.+(chip*chip-1.)*fine;
            }
#endif
        }
        fill=mix(field.rgb,fill,sampleData.z);
        slope*=sampleData.z;
        loose*=sampleData.z;
    }
    // Where initial soil has formed, some fines remain on the chips.
    float litter=1.-smoothstep(.15,.83,field.a);
    fill*=1.-vec3(.18,.22,.29)*litter;
    normal=normalize(normal+slope-normal*dot(normal,slope));
    g.normal=normalize(mix(g.normal,normal,weight));
    g.albedo=mix(g.albedo,clamp(fill,.013,.38),weight);
    g.specular*=1.-weight;
    response=mix(response,vec2(1.)-loose*vec2(.064,.12),weight);
    stand*=1.-weight;
}
#endif
