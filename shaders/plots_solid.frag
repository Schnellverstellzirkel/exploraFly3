#version 460
#extension GL_GOOGLE_include_directive : require
#include "plots_frame.glsl"
#include "plots_light.glsl"
layout(location=0) in vec3 relative;
layout(location=1) in vec3 local;
layout(location=2) in vec3 normal;
layout(location=3) flat in uvec2 info;
layout(location=4) flat in vec4 dimensions;
layout(location=0) out vec4 color;

struct Finish { vec3 diffuse; float f0; float rough; float open; float sunlit; };
float grain(vec2 x){
    uvec2 c=uvec2(ivec2(floor(x)));
    uint z=(c.x*1664525u+c.y*1013904223u)^info.x;
    z^=z>>16;
    z*=0x7feb352du;
    z^=z>>15;
    return float(z>>8u)*(1./16777216.)-.5;
}
float roughNoise(vec2 p){
    vec2 w=fract(p);
    w=w*w*(3.-2.*w);
    return mix(mix(grain(p),grain(p+vec2(1.,0.)),w.x),
               mix(grain(p+vec2(0.,1.)),grain(p+1.),w.x),w.y);
}
float seam(float x,float width,float footprint){
    float d=abs(fract(x+.5)-.5);
    float blur=max(.002,.5*footprint);
    return mix(sat((width+blur-d)/(2.*blur)),2.*width,smoothstep(.22,.68,footprint));
}
Finish wood(vec3 p,float footprint,vec2 seed) {
    vec3 dye=stakeDye(info.x);
    float fidelity=1.-smoothstep(.012,.065,footprint);
    float rough=.78;
    float height=smoothstep(.025,.31,p.z);
    if(info.y==ENDGRAIN){
        float r=length(p.xy+dimensions.z*.35*(seed-.5));
        float lines=sin(r*1060.)*(1.-smoothstep(.0008,.005,footprint));
        dye*=vec3(1.37,1.27,1.13)*(1.+.13*lines);
    }else{
        float low=roughNoise(p.xy*15.+p.z*2.);
        vec2 stripe=vec2(dot(p.xy,vec2(.73,.92))*182.+low,p.z*4.);
        float fine=roughNoise(stripe);
        float split=seam(stripe.x*.31+.16*low,.039,42.*footprint);
        dye*=1.+.28*low+fidelity*(.41*fine-.47*split);
    }
    dye*=mix(vec3(.39,.46,.32),vec3(1.),height);
    return Finish(dye,.035,rough,mix(.58,1.,height),1.);
}

// Finite cylinder test in the direction of each neighbouring bale.
// Suppress diffuse incident light where two wrapped sides meet.
vec2 adjoining(vec2 centre,vec3 p,vec3 beam,float r,float h,float footprint){
    vec2 delta=centre-p.xy;
    float d=length(delta);
    float t=clamp(dot(delta,beam.xy)/max(1.e-5,dot(beam.xy,beam.xy)),0.,
                    max(0.,h-p.z)/max(.001,beam.z));
    float reach=length(delta-beam.xy*t);
    float softness=.024+footprint+.00465*t;
    float shade=1.-smoothstep(r-softness,r+softness,reach);
    float close=(1.-smoothstep(.025,.58,d-r))*(1.-smoothstep(.79,h,p.z));
    return vec2(shade,close);
}

Finish wrapped(vec3 p,float footprint,vec2 seed,inout vec3 n){
    uint around=(info.x>>2u)&15u;
    mat2 axes=farmAxes(dimensions.xy);
    vec3 beam=vec3(transpose(axes)*sun.xy,sun.z);
    vec2 adjacent=vec2(0.);
    for(uint i=0u;i<4u;++i){
        if((around&(1u<<i))==0u)continue;
        vec2 other=i>=2u?vec2(0.,1.34):vec2(1.34,0.);
        if((i&1u)==0u)other=-other;
        adjacent=max(adjacent,adjoining(other,p,beam,dimensions.z,dimensions.w,footprint));
    }
    vec3 dye=mix(vec3(.59,.626,.58),vec3(.74,.742,.697),seed.x);
    float detail=1.-smoothstep(.018,.087,footprint);
    // Film overlaps trace long paths over the shoulders, including the
    // exposed upper end. Fine stretching detail vanishes before undersampling.
    vec2 t=normalize(seed+vec2(.22,-.48)+vec2(.001));
    vec2 face=vec2(dot(t,p.xy),dot(vec2(-t.y,t.x),p.xy));
    float band=3.12*(face.y+.32*p.z+seed.x);
    float join=seam(band,.022,footprint*3.12);
    float crease=sin(6.28318*band)*.021;
    float vertical=sin(face.y*102.+11.*sin(face.x*6.3+seed.y*3.)+p.z*4.8);
    float fold=cos(face.x*61.+sin(face.y*5.2)*5.+p.z*3.2);
    float crinkle=roughNoise(vec2(face.x*26.+p.z*13.,p.z*32.+face.y*19.));
    vec2 slope=t*(.036*fold+.041*crinkle)+vec2(-t.y,t.x)*(.028*vertical+crease);
    vec3 perturb=vec3(axes*slope,.025*crinkle);
    n=normalize(n+detail*perturb);
    float soil=1.-smoothstep(.02,.15+.04*crinkle,p.z);
    dye*=1.+detail*(.019*vertical+.021*fold+.047*crinkle)-.046*join;
    dye*=mix(vec3(1.),vec3(.57,.48,.35),soil);
    float open=(1.-.6*adjacent.y)*mix(.44,1.,smoothstep(.0,.44,p.z));
    return Finish(dye,.043,.33+.13*seed.y+.15*soil,open,1.-adjacent.x);
}

Finish metal(vec3 p,float footprint,vec2 seed){
    if(info.y==CERAMIC)return Finish(vec3(.022,.026,.025),.045,.39,.69,1.);
    bool joint=info.y==LATCH||info.y==HINGE;
    float zinc=roughNoise(vec2(p.x*52.+p.z*26.,p.y*47.+p.z*71.));
    float variance=1.-smoothstep(.005,.032,footprint);
    vec3 pigment=joint?vec3(.079,.071,.056):vec3(.168,.181,.187);
    pigment*=.92+.19*seed.x+.27*zinc*variance;
    return Finish(pigment,joint?.24:.325,.43+.12*seed.y,.89,1.);
}

void main(){
    vec3 n=normalize(normal);
    vec3 view=-normalize(relative);
    vec2 seed=seedOf(info.x);
    vec3 dx=dFdx(local),dy=dFdy(local);
    float footprint=sqrt(max(dot(dx,dx),dot(dy,dy)));
    Finish mat;
    if(info.y<=ENDGRAIN)mat=wood(local,footprint,seed);
    else if(info.y==FILM)mat=wrapped(local,footprint,seed,n);
    else mat=metal(local,footprint,seed);
    Irradiance env=illumination(relative);
    vec3 faceLight=env.bounce*(.5-.5*n.z)+incidentSky(n,env.sky,env.clearSky);
    vec3 h=view+sun.xyz;
    h*=inversesqrt(max(1.e-9,dot(h,h)));
    float nl=max(0.,dot(n,sun.xyz)),nv=max(.001,dot(n,view));
    float nh=max(0.,dot(n,h));
    float angular=info.y==FILM?1.6:info.y<=ENDGRAIN?18.:39.;
    float variance=sq(min(.62,footprint*angular))*.25;
    float a2=min(1.,sq(sq(mat.rough))+variance);
    float D=invPi*a2/sq(1.+(a2-1.)*sq(nh));
    float smith=.5/max(.001,nl*sqrt(a2+(1.-a2)*sq(nv))+nv*sqrt(a2+(1.-a2)*sq(nl)));
    float x=1.-sat(dot(view,h));
    float fresnel=mat.f0+(1.-mat.f0)*x*sq(sq(x));
    vec3 beam=env.solar*(nl*mat.sunlit);
    vec3 colorLinear=mat.diffuse*(faceLight*mat.open+beam*invPi);
    vec3 skyReflection=mix(env.bounce,env.sky,smoothstep(-.4,.4,reflect(-view,n).z));
    colorLinear+=beam*(D*smith*fresnel)+mat.open*mat.f0*skyReflection;
    color=aerial(relative,colorLinear,gl_FragCoord.w,gl_FragCoord.xy);
}
