#ifndef EXPLORA_VILLAGES_CLEARANCE
#define EXPLORA_VILLAGES_CLEARANCE
#ifndef VILLAGE_CLEARANCE_BINDING
#define VILLAGE_CLEARANCE_BINDING 28
#endif
layout(std430,binding=VILLAGE_CLEARANCE_BINDING) readonly buffer VillageCover {
    uint villageWords[];
};

// x is signed distance to the nearest roof, landing or farm enclosure.
// y measures only the doorway landings. z is a small worn spot at the
// step or service door. w is distance to the edge of a drive, including
// caps at turns. Island coordinates start at SW.
vec4 villageFootprint(int region,vec2 islandMetres){
    if(uint(region)>=6u)return vec4(8.);
    uint base=uint(region)*3u;
    uvec2 tile=uvec2(ivec2(floor(islandMetres*(1./32.))));
    uint begin=villageWords[base],span=villageWords[base+1u];
    uvec2 page=(tile>>2u)-uvec2(begin&65535u,begin>>16u);
    if(any(greaterThanEqual(page,uvec2(span&65535u,span>>16u))))return vec4(8.);
    uint offset=villageWords[villageWords[base+2u]+page.y*(span&65535u)+page.x];
    if(offset==0u)return vec4(8.);
    uint list=villageWords[offset+(tile.y&3u)*4u+(tile.x&3u)];
    vec2 p=islandMetres-(vec2(tile)*32.+16.);
    vec3 nearest=vec3(64.);
    float drive=8.;
    for(uint i=0u,n=list&255u,k=list>>8u;i<n;++i,k+=3u){
        vec2 d=p-unpackSnorm2x16(villageWords[k])*(32767./256.);
        vec2 axis=unpackSnorm2x16(villageWords[k+1u]);
        uint extent=villageWords[k+2u];
        vec2 halfSize=vec2(extent&16383u,(extent>>16u)&16383u)*(1./256.);
        vec2 local=vec2(dot(d,axis),dot(d,vec2(-axis.y,axis.x)));
        vec2 q=abs(local)-halfSize;
        if((extent&32768u)!=0u){
            drive=min(drive,length(vec2(max(q.x,0.),local.y))-halfSize.y);
            continue;
        }
        vec2 outside=max(q,0.);
        float gap=dot(outside,outside)+min(0.,max(q.x,q.y));
        nearest.x=min(nearest.x,gap);
        uint kind=extent>>30u;
        if(kind==1u)nearest.y=min(nearest.y,gap);
        if((kind&1u)!=0u){
            vec2 weather=kind==1u?vec2(abs(local.x)-.27,abs(local.y+1.31)-.035):
                 vec2(abs(local.x-halfSize.x-.34)-.35,abs(local.y)-min((halfSize.y-.29)*.78,2.1));
            vec2 outer=max(weather,0.);
            nearest.z=min(nearest.z,dot(outer,outer)+min(0.,max(weather.x,weather.y)));
        }
    }
    vec3 gap=sqrt(max(nearest,0.))+min(nearest,0.);
    return vec4(min(gap.x,drive),gap.yz,drive);
}
vec2 villageMargins(int region,vec2 islandMetres){
    return villageFootprint(region,islandMetres).xy;
}
float villageClearance(int region,vec2 islandMetres){
    return villageMargins(region,islandMetres).x;
}
#endif
