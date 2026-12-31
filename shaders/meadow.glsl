#ifndef EXPLORA_MEADOW
#define EXPLORA_MEADOW
// NDVI measures green biomass. A low value on a flat valley floor can
// also mean a recent cut or exposed soil. Let that layer keep its coverage
// as it dries. Preserve the boulder beach, bright rock, cliffs and snow.
float grassSoil(float h,float up,vec4 survey){
    float floorMask=smoothstep(.07,.78,h)*(1.-smoothstep(330.,680.,h))*smoothstep(.85,.96,up);
    return floorMask*smoothstep(.06,.32,survey.r)*(1.-smoothstep(.63,.82,survey.a));
}

// N50 cultivated polygons contain separately worked parcels.
// Look up the compact 160 m page before fetching any material. Both charts
// in the page have a 20 m duplicated border, including across N50 faces.
vec4 mappedMeadow(vec2 metres,float footprint,float cosine,vec3 view){
#ifdef FLY_PLOTS_CONTROL
    return vec4(0.);
#else
    vec2 cell=metres*.10;
    vec2 tile=floor(cell*(1./16.));
    ivec2 key=ivec2(tile)+ivec2(0,plotHeight);
    vec2 page=round(texelFetch(plotsAtlas,key,0).rg*255.)-1.;
    if(page.x<0.)return vec4(0.);
    vec2 invSize=1./vec2(textureSize(plotsAtlas,0));
    // A 256² directory follows the lidar atlas. Columns pair the colour
    // and parcel charts side by side, with a two-texel inset.
    vec2 pixel=page*vec2(40.,20.)+vec2(2.,plotHeight+256+2)+cell-16.*tile;
    float pitch2=.0025*footprint*footprint*(cosine+1./cosine);
    vec4 field=textureLod(plotsAtlas,pixel*invSize,.5*log2(clamp(pitch2,1.,4.)));
    field*=1.-smoothstep(15.,36.,footprint);
    if(field.a<=0.)return vec4(0.);
    vec3 rgb=.2*field.rgb;
    if(footprint<6.){
        vec4 row=textureLod(plotsAtlas,(pixel+vec2(20.,0.))*invSize,0.);
        float d=abs(30.*(row.b-.5));
        float span=footprint*inversesqrt(cosine);
        float margin=(1.-smoothstep(.0,1.43+.51*span,d))/(1.+.39*span);
        margin*=1.-smoothstep(2.,6.,footprint);
        rgb*=1.-vec3(.54,.27,.46)*margin;
#ifndef MIRRORED
        if(footprint<2.8 && row.a>0.){
            // Heading and implement width belong to a whole parcel. Use
            // the nearest frame and reject mixed footprints. Interpolating
            // the heading itself makes the rows turn at each 10 m sample.
            vec2 frame=texelFetch(plotsAtlas,ivec2(pixel)+ivec2(20,0),0).rg;
            vec2 delta=abs(row.rg-frame);
            float confidence=1.-smoothstep(.0001,.004,max(delta.x,delta.y));
            float heading=pi*(frame.x-.5);
            vec2 axis=vec2(cos(heading),sin(heading));
            vec2 across=vec2(-axis.y,axis.x);
            vec2 p=metres-20480.;
            float along=dot(p,axis);
            float width=2.74+.68*frame.y;
            float t=dot(p,across)+.56*sin(.042*along)+.14*sin(.18*along);
            // Project the pixel onto the swath normal. Broaden the narrow
            // residue by the pixel variance while preserving its integral.
            float v=dot(across,view.xy)/cosine;
            float pitch=footprint*sqrt(cosine*(1.+v*v));
            float sigma=.34;
            float invSigma=inversesqrt(sigma*sigma+pitch*pitch/12.);
            float u=(fract(t/width+.5)-.5)*width*invSigma;
            float hay=sigma*(invSigma*exp2(-.721348*u*u)-2.50663/width);
            float lay=-.5*dot(axis,view.xy+sun.xy);
            float cut=.137*hay+.055*lay*cos(pi*t/width);
            cut*=confidence*smoothstep(3.,10.,d);
            rgb*=1.+row.a*cut*(1.-smoothstep(.36,2.8,max(footprint,pitch)));
        }
#endif
    }
    return vec4(rgb,field.a);
#endif
}

// Neighbouring holdings compete in row coordinates. Filter the bisector
// separately from the outer fringe, conserving colour across a close pass.
// The output is premultiplied linear diffuse reflectance, like a survey plot.
vec4 fieldResponse(uint address,vec2 p,float footprint,float growth){
    uint list=villageWords[(address&0x7fffffffu)+16u];
    if(list==0u)return vec4(0.);
    float first=-32.,second=-32.;
    vec4 lead=vec4(0.),other=vec4(0.);
    vec2 row=vec2(0.);
    for(uint i=0u,n=list&255u,k=list>>8u;i<n;++i,k+=4u){
        vec2 d=p-unpackSnorm2x16(villageWords[k])*(32767./64.);
        vec2 u=unpackSnorm2x16(villageWords[k+1u]);
        uint extent=villageWords[k+2u];
        vec2 radius=vec2(extent&65535u,extent>>16u)*(1./256.);
        vec2 st=vec2(dot(d,u),dot(d,vec2(-u.y,u.x)));
        vec2 q=abs(st)/radius;
        float major=max(q.x,q.y),minor=min(q.x,q.y);
        // The outer distance in metres bounds both blends, so a field
        // absent from the next tile can have no weight at its boundary.
        vec2 rim=radius-abs(st);
        float score=min(min(rim.x,rim.y),
                        (1.-major-.066*minor*minor)*min(48.,min(radius.x,radius.y)));
        if(score<=second)continue;
        vec4 field=unpackUnorm4x8(villageWords[k+3u]);
        if(score>first){
            second=first; other=lead;
            first=score; lead=field;
            row=st;
        }else{
            second=score; other=field;
        }
    }
    float ramp=.65+.50*footprint;
    if(first<=-ramp-1.)return vec4(0.);
    float edge=max(first,0.)-second;
    float cover=smoothstep(-ramp-1.,ramp+3.,first)*
                (1.-smoothstep(5.,19.,footprint))*smoothstep(.0,.48,growth);
    vec3 base=mix(other.rgb,lead.rgb,smoothstep(-ramp,ramp,edge))*.2;
    // Uncut margins and a change of lay on adjacent mower passes. Integrate
    // the alternating optical response over the projected ground footprint.
    float turn=min(first,edge*.5);
    float bank=(1.-smoothstep(.0,.88+ramp,turn))/(1.+.45*footprint);
    float spacing=2.7+lead.g*3.1;
    float recent=smoothstep(.57,.98,lead.a);
    float swath=cos((row.y+.58*sin(.066*row.x))*pi/spacing);
    float cut=swath*(1.-smoothstep(.12,spacing,footprint))*recent*smoothstep(0.,ramp+2.,turn);
    vec3 response=base*(1.+.056*cut)*(1.-vec3(.29,.13,.26)*bank);
    return vec4(response,1.)*cover;
}
#endif
