#ifndef APPROACH_OPTICS_GLSL
#define APPROACH_OPTICS_GLSL

// Shared Kerrville atmospheric optics, procedural hashes, and curved acrylic
// windshield scatter shared verbatim by approach.comp (terrain/sky) and
// airfield_props.frag (3D Blender hangars, live oaks, runway hardware).

float hash21(vec2 p){
    vec3 q=fract(vec3(p.xyx)*.1031);
    q+=dot(q,q.yzx+33.33);
    return fract((q.x+q.y)*q.z);
}

vec2 hash22(vec2 p){
    vec3 q=fract(vec3(p.xyx)*vec3(.1031,.1030,.0973));
    q+=dot(q,q.yzx+33.33);
    return fract((q.xx+q.yz)*q.zy);
}

float vnoise(vec2 p){
    vec2 i=floor(p);
    vec2 f=fract(p);
    vec2 u=f*f*(3.-2.*f);
    float a=hash21(i);
    float b=hash21(i+vec2(1.,0.));
    float c=hash21(i+vec2(0.,1.));
    float d=hash21(i+vec2(1.,1.));
    return mix(mix(a,b,u.x),mix(c,d,u.x),u.y);
}

const mat2 rot37=mat2(.798636,.601815,-.601815,.798636);
const mat2 rotN41=mat2(.754710,-.656059,.656059,.754710);
const mat2 rot67=mat2(.390731,.920505,-.920505,.390731);

vec3 skyLight(vec3 ray){
    vec3 dir=normalize(ray);
    float elev=max(0.,dir.z);
    vec3 zenith=vec3(.076,.346,.704);
    vec3 horizon=vec3(.282,.638,.840);
    vec3 sky=mix(zenith,horizon,exp2(-elev*9.8));
    float mu=max(0.,dot(dir,sunlight.xyz));
    float mu2=mu*mu, mu4=mu2*mu2, mu8=mu4*mu4;
    vec3 broadGlow=vec3(.16,.50,.80)*mu8*exp2(-elev*4.4);
    vec3 tightCore=vec3(.50,.92,1.18)*(mu8*mu8*mu8*mu4)*exp2(-elev*3.0);
    return sky+broadGlow+tightCore;
}

vec3 aerialPerspective(vec3 color,vec3 ray,float z){
    vec3 dir=normalize(ray);
    float mu=max(0.,dot(dir,sunlight.xyz));
    float mu2=mu*mu, mu4=mu2*mu2;
    vec3 haze=mix(vec3(.215,.368,.508),vec3(.425,.708,.868),mu4*.60+.14);
    float horizBand=exp2(-max(0.,dir.z)*18.);
    float muFwd=mu4*mu;
    float trans=exp2(-z*(.000120+.000085*muFwd*horizBand));
    float nearMist=exp2(-z*(.00100+.00125*muFwd*mu*horizBand));
    vec3 blended=mix(haze*.90,color,mix(.53,1.,nearMist));
    return mix(haze,blended,trans);
}

vec3 windshieldScatter(vec3 worldRay,vec3 cabinRay,vec3 sceneLight){
    vec3 wr=normalize(worldRay);
    vec3 cr=normalize(cabinRay);
    float mu=clamp(dot(wr,sunlight.xyz),-1.,1.);

    vec3 eyeC=pilot();
    float tWs=clamp((.55-eyeC.y-.72*eyeC.z)/max(.25,cr.y+.72*cr.z),.15,1.25);
    vec3 wPos=eyeC+cr*tWs;
    vec3 canopyN=normalize(vec3(wPos.x*.85,.78,.58));
    float uF=1.-max(.22,dot(cr,canopyN));
    float uF2=uF*uF;
    float fresnelPlex=.04+.96*(uF2*uF2*uF);
    float curveGain=.62+1.45*fresnelPlex;

    const float g1=.948, g2=.845;
    float d1=max(1e-4,1.+g1*g1-2.*g1*mu);
    float d2=max(1e-4,1.+g2*g2-2.*g2*mu);
    float cs1=1.5*(1.-g1*g1)/(2.+g1*g1)*(1.+mu*mu)/(d1*sqrt(d1));
    float cs2=1.5*(1.-g2*g2)/(2.+g2*g2)*(1.+mu*mu)/(d2*sqrt(d2));

    float upperArch=smoothstep(-.12,.16,cr.z)*smoothstep(.12,-.38,cr.x);
    vec3 aureole=vec3(.22,.70,1.16)*min(cs1*.0036*(.25+1.10*upperArch),.58);
    vec3 broadMie=vec3(.30,.64,.96)*(cs2*.0048)*curveGain*(.38+.88*upperArch);

    vec3 defectGlare=vec3(0.);
    float sunCone=smoothstep(.74,.98,mu);
    if(sunCone>0.01){
        vec2 wuv=wPos.xz;
        vec3 lCab=sunlight.xyz*cabinAxes();
        vec2 qProj=lCab.xz-cr.xz;
        vec2 qDir=qProj*inversesqrt(max(1e-8,dot(qProj,qProj)));

        vec2 swC=wuv-vec2(-.15,-.03);
        float swR=length(swC)+1e-4;
        float swAlign=1.-abs(dot(qDir,vec2(-swC.y,swC.x)/swR));
        float swStreak=smoothstep(.54,.92,vnoise(vec2(swR*165.,dot(swC,vec2(3.4,-2.1))*8.)))
                      *swAlign*swAlign;

        vec2 s1Uv=rot37*wuv;
        float al1=1.-abs(dot(qDir,vec2(.7986,-.6018)));
        float sc1=smoothstep(.82,.97,vnoise(vec2(s1Uv.x*185.,s1Uv.y*6.2+11.3)))*al1*al1;

        vec2 s2Uv=rotN41*wuv;
        float al2=1.-abs(dot(qDir,vec2(.7547,.6561)));
        float sc2=smoothstep(.84,.975,vnoise(vec2(s2Uv.x*215.+4.7,s2Uv.y*7.0)))*al2*al2;

        vec2 dCell=floor(wuv*44.);
        vec2 dFrac=fract(wuv*44.);
        vec2 dRand=hash22(dCell+vec2(19.3,7.1));
        float dDist=length(dFrac-(.25+.5*dRand));
        float dustMote=step(.88,hash21(dCell+vec2(3.7,41.2)))
                      *exp2(-dDist*dDist*2600.)*(.45+.55*dRand.x);

        float sc2Cone=sunCone*sunCone;
        float forwardGain=sc2Cone*curveGain*(.50+.95*upperArch);
        float scratchSum=(swStreak*.115+(sc1+sc2)*.165)*forwardGain;
        float dustSum=dustMote*.12*(sc2Cone*sunCone)*(.5+.85*upperArch);
        defectGlare=vec3(.86,.96,1.06)*scratchSum+vec3(.96,1.00,1.06)*dustSum;
    }

    float cowlBand=smoothstep(-.01,-.28,cr.z)*smoothstep(.54,-.10,abs(cr.x+.05));
    float cowlArc=smoothstep(-.18,.12,wPos.x+wPos.z*.35)*(1.-smoothstep(.35,.55,abs(wPos.x)));
    vec3 cowlRefl=vec3(.52,.66,.74)*(cowlBand*(.55+.45*cowlArc))*(.011+.038*fresnelPlex);

    float trans=1.-clamp(cs2*.0024*(.4+.8*upperArch),.0,.048);
    return sceneLight*trans+aureole+broadMie+defectGlare+cowlRefl;
}

#endif
