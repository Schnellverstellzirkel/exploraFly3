#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
#include "sights.glsl"
layout(location=5) in float skyShift;

// Average unpolarised light AFTER the multiple internal reflections
// of the clear canopy sheet. Evaluate both faces at once, from either
// side. Surface roughness is independent of the thickness of the sheet.
vec2 sheet(float cosine,float index,float extinction){
    float eta2=index*index;
    float ct=sqrt(eta2-1.+cosine*cosine);
    vec2 k=vec2(1.,eta2)*cosine;
    vec2 r=(k-ct)/(k+ct);
    r*=r;
    float tau=exp(-extinction*index/ct);
    vec2 t=(1.-r)*(1.-r)*tau/(1.-r*r*tau*tau);
    return vec2(dot(r+r*tau*t,vec2(.5)),dot(t,vec2(.5)));
}
void main(){
    vec3 v=normalize(-relative);
    if(material==GLASS&&details.w>.5){
        vec3 fn=faceforward(normalize(normal),-v,normal);
        color=vec4(sightReflection(reflect(-v,fn)),sightReflectance(max(0.,dot(fn,v))));
        return;
    }
    bool inside=craft.origin.w>.5;
    if(inside==gl_FrontFacing)discard;
    vec3 n=normalize(normal)*(inside?-1.:1.);
    float nv=clamp(dot(n,v),0.,1.);
    bool front=material==WINDSCREEN;
    vec2 rt=sheet(nv,front?1.52:1.49,front?.044:.011);
    vec3 reflected=reflect(-v,n);
    vec3 reflection=environment(reflected,front?.054:.082);
    // The cockpit blocks sky lighting from below the sill. The interior
    // is still approximated by a diffuse bounce until local reflections.
    if(inside){
        float up=dot(reflected,craft.up.xyz);
        float opening=smoothstep(-.44,.09,up);
        reflection=mix(ambient.rgb*.032,reflection,opening);
    }
    vec3 glint=direct.rgb*max(0.,dot(n,sun.xyz))*visibility()*specular(n,v,vec3(.041),.13);
    vec3 aeroGlaze=vec3(0.);
    float boost=clamp(craft.instruments.x,0.,1.);
    float drive=boost*boost*(3.-2.*boost);
    float alt=max(0.,craft.instruments.y);
    float tempRatio=clamp(1.-2.25577e-5*alt,.75,1.);
    float casMach=craft.engine.x*(.514444/(340.294*sqrt(tempRatio)));
    float mach=max(casMach,mix(.37,3.,drive));
    if(mach>.75){
        float rho=clamp(exp(-alt/8500.),.18,1.);
        float fres=pow5(1.-nv);
        float t=options.x;
        vec3 localN=transpose(bodyAxes())*n;
        float bow=pow(max(0.,localN.y),1.8);
        // Keep interior cockpit view clear while giving exterior glazing bow-shock & frost cues.
        float viewGain=inside?.22:1.;
        float vapor=exp(-pow((mach-1.02)/.24,2.))*rho*(.45+.55*sin(localPos.y*12.-t*54.));
        vec3 mist=vec3(.74,.84,.96)*vapor*(.28+.72*fres)*viewGain*.22;
        float heat=smoothstep(1.25,3.,mach)*rho;
        float shimmer=.88+.12*sin(localPos.y*24.+abs(localPos.x)*14.-t*64.);
        vec3 edgeGlow=mix(vec3(.35,.60,1.05),vec3(1.65,.62,.14),bow*smoothstep(1.8,3.,mach))
                      *heat*(fres*.68+bow*.42)*shimmer*viewGain*.42;
        aeroGlaze=mist+edgeGlow;
    }
    float alpha=1.-rt.y;
    float outAlpha=clamp(alpha+min(.45,dot(aeroGlaze,vec3(.25))),alpha,1.);
    color=vec4((rt.x*reflection+glint+aeroGlaze)/max(.001,outAlpha),outAlpha);
}
