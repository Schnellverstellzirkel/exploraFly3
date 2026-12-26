#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "rearview.glsl"
#include "livery.glsl"
#include "skin.glsl"
#include "stencil.glsl"
#define PILOT_YARN
#include "aviator.glsl"
#include "rigging.glsl"
layout(location=5) in float skyShift;
void main(){
    bool rearPass=craft.engine.w>1.5;
    vec3 from=rearPass?craft.origin.xyz+bodyAxes()*rear.centre.xyz:vec3(0.);
    vec3 n=normalize(normal),v=normalize(from-relative);
    bool rearGlass=material==STEEL&&details.w<-.5&&!rearPass&&rear.centre.w>.5;
    if(rearGlass) {
        // Solve the optical surface on the eye ray. Interpolated
        // normals otherwise trace the chords of the tessellated lens.
        vec3 direction=transpose(bodyAxes())*(-v);
        vec3 origin=rear.eye.xyz-rear.sphere.xyz;
        vec3 h=origin-dot(origin,direction)*direction;
        float s=sqrt(max(0.,rear.sphere.w*rear.sphere.w-dot(h,h)));
        n=bodyAxes()*normalize(h-s*direction);
    }
    vec3 p=localPos;
    float rough=.35,metal=0.;
    vec3 localN=transpose(bodyAxes())*n;
    vec3 base=localN.z>0.?deck:pale;
    vec3 pixel=fwidth(localPos);
    float crownPixel=fwidth(details.w);
    if(material==BODY)base=bodyPaint(p,pixel,details.w,crownPixel);
    if(material==WING)base=wingPaint(p,pixel,details.w==0.?localN.z>0.:details.w>0.);
    if(material==SPINNER){base=p.y>=4.99?white:vec3(.009,.013,.022);rough=p.y>=4.99?.29:.31;}
    if(material==FIN||material==FINLET)base=pale;
    if(material==TAIL){
        float strip=paintEdge(details.x-.123,fwidth(details.x));
        base=mix(pale,deck,max(strip,step(0.,localN.z)));
    }
    if(material==PROP){base=length(p.xz)>1.884?vec3(.84,.49,.032):vec3(.012,.014,.016);rough=.43;}
    if(material==HOOD)base=pale;
    if(material==RAIL)base=deck;
    if(material==DARK){base=vec3(.007,.009,.011);rough=.63;}
    if(material==STEEL){base=vec3(.42,.46,.49);metal=.94;rough=.255;}
    if(material==STEEL&&details.w<-.5){base=vec3(.807,.828,.828);metal=1.;rough=.09;}
    if(material==PAINT){
        const vec3 enamel[]=vec3[](pale,deck,black,vec3(.115,.125,.139),
            vec3(.51,.52,.52),vec3(.54,.32,.11),red,vec3(.82,.48,.034),
            vec3(.009,.011,.013),vec3(.082,.092,.057));
        int finish=clamp(int(details.w+.5),0,9);
        base=enamel[finish];
        metal=finish>=3&&finish<=5?.88:0.;
        rough=finish>=8?.71:finish==3?.47:finish==4?.29:finish==5?.32:.355;
    }
    vec3 emitted=vec3(0.);
    if(material==BEACON)emitted=airframeLights(details.w,transpose(bodyAxes())*v,pixel,base,rough);
    if(material==EXHAUST){
        // A rolled, burnished edge gives way to dark oxide and hot-section soot.
        float s=details.w;
        if(s<.5){
            float t=details.y;
            base=mix(vec3(.073,.057,.044),vec3(.176,.129,.100),t);
            base=mix(base,vec3(.081,.078,.105),smoothstep(.59,.87,t));
            metal=.74;
            rough=.42-.13*t;
        }else if(s<1.5){
            base=vec3(.35,.29,.238);metal=.88;rough=.29;
        }else{
            base=vec3(.014,.011,.010);rough=.66;
        }
    }
    float ao=details.z;
    if(material>=SEAT&&material<=VISOR)pilotMaterial(material,p,n,v,base,rough,metal,ao);
    serviceMarks(base,rough,p,localN,pixel,n);
    if(material<=SPINNER||material==RAIL||(material==PAINT&&metal==0.&&details.w<7.5))
        applyPaint(base,rough,n,p,localN);
    skin(base,rough,metal,n,ao,p,localN,pixel);
    vec3 f0=mix(vec3(.042),base,metal);
    float nv=max(.001,dot(n,v)),nl=max(0.,dot(n,sun.xyz));
    vec3 diffuse=base*((1.-metal)*.96);
    float skyEnergy=aircraftSky(n.z,details.z,skyShift);
    if(material==CLOTHING&&pilotCloth()){
        vec3 radiance=pilotScatter(n,v,base,nv,nl,ao,rough,skyEnergy);
        color=vec4(radiance,rearPass?1.:-1./gl_FragCoord.w);
        return;
    }
    vec3 skyIrradiance=mix(vec3(.057,.062,.047)*max(.0,sun.z)/pi,cloudAmbient(relative.xy,grid.eye.z+relative.z),skyEnergy);
    vec3 directSun=direct.rgb*visibility()*nl;
    vec3 beam=directSun*(diffuse/pi+specular(n,v,f0,rough));
    vec3 reflected=reflect(-v,n);
    vec3 image=environment(reflected,rough);
    if(rearGlass) {
        image=mirrorLight(reflected,image);
        ao=1.;
    }
    vec3 sheen=image*mix(f0,vec3(1.-rough),pow5(1.-nv));
    // Signed axial distance marks opaque aircraft pixels for temporal resolve.
    color=vec4(emitted+beam+(skyIrradiance*diffuse+sheen)*ao,material==PROP?-65504.:-1./gl_FragCoord.w);
    if(rearPass)color.a=1.;
}
