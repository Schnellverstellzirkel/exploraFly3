#ifndef EXPLORA_MEADOW
#define EXPLORA_MEADOW
// NDVI measures green biomass. A low value on a flat valley floor can
// also mean a recent cut or exposed soil. Let that layer keep its coverage
// as it dries. Preserve the boulder beach, bright rock, cliffs and snow.
float grassSoil(float h,float up,vec4 survey){
    float floorMask=smoothstep(.72,4.2,h)*(1.-smoothstep(330.,680.,h))*smoothstep(.85,.96,up);
    return floorMask*smoothstep(.09,.34,survey.r)*(1.-smoothstep(.60,.78,survey.a));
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
