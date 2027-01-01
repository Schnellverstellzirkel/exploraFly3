#ifndef FLY_ROADWAY
#define FLY_ROADWAY
#include "coverage.glsl"
#include "binder.glsl"

// Layout and guard band are shared by all surfaces on either side of
// an abutment. The road is a continuous envelope of variable-radius
// discs rather than a strip of independent quads.
layout(binding=10,std430) readonly buffer Corridors { uint corridor[]; };
float roadFloat(uint k){return uintBitsToFloat(corridor[k]);}
vec2 roadPair(uint k){return uintBitsToFloat(uvec2(corridor[k],corridor[k+1]));}

struct RoadFace {
    vec3 base;
    float coverage;
    float gravel;
    float under;
    uint kind;
};

// The local streets have a narrow solar return from a smaller fraction of
// the surface. Integrate the same GGX interface over the upper hemisphere
// for the sky term and attenuate the outgoing diffuse light accordingly.
vec3 roadReflection(RoadFace street,vec3 ray,vec3 diffuse,vec3 sky,vec3 direct,float L,float V){
    float angle=1.-V;
    angle*=angle;
    bool local=street.kind==1u;
    float alpha=local?.185:.512;
    float reflected=local?.03772+angle*(.01770+angle*(.36636-.14202*angle))
                         :.02933+.09693*angle*angle;
    vec3 h=sunlight.xyz-ray;
    float lobe=binderGGX(L,V,dot(h,h),alpha*alpha);
    // Exposed stone interrupts the continuous binder between wheel paths.
    return (local?.195:.60)*(reflected*(sky-diffuse)+3.14159265*direct*lobe);
}

float lineStroke(float x,float halfWidth,vec2 span){
    // Second-moment closure of the pixel and a tent reconstruction
    // filter. Preserve total pigment as the stripe becomes subpixel.
    // The projected square contributes 1/12 and the tent 1/6 of
    // squared width. A normalized parabolic kernel has variance R²/5.
    float radius=sqrt(dot(span,span)*1.25+.000125);
    vec2 z=vec2(halfWidth-x,halfWidth+x)/radius;
    vec2 t=clamp(z,vec2(-1.),vec2(1.));
    t=1.5*t-.5*t*t*t;
    return .5*(t.x+t.y);
}

RoadFace roadFinish(vec3 point,mat2 J,bool onDeck){
    RoadFace result=RoadFace(vec3(0.),0.,0.,0.,0u);
    vec2 p=point.xy;
    vec2 uv=(p-coverBounds.xy)/coverBounds.zw;
    if(any(lessThan(uv,vec2(0.)))||any(greaterThanEqual(uv,vec2(1.))))return result;
    uvec2 cell=uvec2(uv*256.);
    uint data=corridor[cell.y*256u+cell.x];
    if(data==0u)return result;
    float footprint=max(length(J[0]),length(J[1]));
    if(footprint>=15.)return result;
    uint begin=data>>8,end=begin+(data&255u);
    float gap=6.,outer=6.,station=0.,axisDistance=0.,width=0.;
    vec2 tangent=vec2(1.,0.);
    uint route=0u;
    for(uint i=begin;i<end;++i){
        uint index=corridor[i];
        uint k=index&0x7fffffffu;
        vec2 delta=p-roadPair(k);
        vec2 axis=roadPair(k+2);
        float s=dot(delta,axis);
        float side=dot(delta,vec2(axis.y,-axis.x));
        if((index&0x80000000u)!=0u){
            if(!onDeck){
                vec2 clearance=abs(vec2(s,side))-roadPair(k+4);
                float rise=roadFloat(k+6)+dot(roadPair(k+7),vec2(s,side))-point.z;
                result.under=max(result.under,(1.-smoothstep(-.4,.15,max(clearance.x,clearance.y)))
                                  *smoothstep(.10,.43,rise));
            }
            continue;
        }
        // Minimize length(p-centre(u)) - radius(u) analytically.
        float ds=roadFloat(k+4);
        float offset=clamp(s+abs(side)*roadFloat(k+8),0.,ds);
        float r=roadFloat(k+6)+offset*roadFloat(k+7);
        float d=length(vec2(s-offset,side))-r;
        uint owner=corridor[k+9];
        if(d<gap){
            if(owner!=route)outer=min(outer,gap);
            tangent=axis;
            station=roadFloat(k+5)+clamp(s,0.,ds);
            axisDistance=side;
            width=r;
            gap=d;
            route=owner;
        }else if(owner!=route)outer=min(outer,d);
    }
    if(gap>3.9||route==0u)return result;
    vec2 across=abs(vec2(tangent.y,-tangent.x)*J);
    vec2 along=abs(tangent*J);
    float acrossSize=across.x+across.y;
    float alongSize=along.x+along.y;
    // A long footprint parallel to a carriageway can still resolve the
    // shoulders. Limit the anisotropy at 3:1 near joints and bends.
    float narrow=min(footprint,max(footprint/3.,acrossSize));
    float resolve=1.-smoothstep(2.,5.,narrow);
    if(resolve<=0.)return result;
    float small=1.-smoothstep(.12,1.,footprint);
    float grain=vnoise(p*.47+19.2)-.5;
    float grit=small>0.?small*(vnoise(rot37*p*6.4)-.5):0.;
    float edge=gap+grain*.14+grit*.052;
    float intact=resolve*(1.-result.under);
    result.gravel=(1.-smoothstep(.12,1.35+.60*footprint,edge))*intact;
    result.coverage=lineArea(-edge,across+vec2(.024))*intact;
    if(result.coverage<=0.)return result;

    uint kind=route&3u;
    result.kind=kind;
    float side=abs(axisDistance);
    float lanes=kind==2u?2.:1.;
    float spacing=clamp((width-.36)/lanes,2.4,3.64);
    // Material wear travels along an arc-length coordinate. Left and
    // right wheel tracks share a low-frequency meander in each lane.
    float stripe=min(abs(side-.5*spacing),abs(side-(lanes-.5)*spacing));
    float track=abs(stripe-.78+.08*grain);
    float wear=exp2(-9.*track*track)*(1.-smoothstep(.22,1.5,acrossSize));
    float patches=vnoise(p*.053+3.1)-.5;
    // The surveyed arterial contains more light aggregate than the
    // narrower approach road. Keep unclassified service areas separate.
    float albedo=(kind==0u?.240:kind==1u?.155:.261)
                 *(1.+.25*patches+.16*grain+.24*grit-.118*wear);
    vec3 asphalt=vec3(1.,1.02,1.04)*albedo;
    if(kind!=0u){
        float roadClass=kind==2u?1.:smoothstep(3.43,3.67,width);
        float white=lineStroke(edge+.27,.064,across)*smoothstep(-.17,.72,outer);
        if(kind==2u){
            float dash=stripes(station/12.192,.25,alongSize/12.192);
            white=max(white,dash*lineStroke(side-spacing,.060,across));
        }
        float yellow=lineStroke(axisDistance-.127,.055,across)
                    +lineStroke(axisDistance+.127,.055,across);
        float pigment=roadClass*clamp(.83+.32*grit+.18*patches,0.,1.);
        asphalt=mix(asphalt,vec3(.76,.725,.628),white*pigment);
        asphalt=mix(asphalt,vec3(.79,.502,.065),clamp(yellow*pigment,0.,1.));
    }
    result.base=asphalt;
    return result;
}
#endif
