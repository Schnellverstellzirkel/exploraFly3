#ifndef FLY_PAVEMENT_GLSL
#define FLY_PAVEMENT_GLSL
#include "azimuth.glsl"

// Visibility of the white binder through its dielectric interface.
// The specular term uses a height-correlated Smith distribution.
float fifthPower(float x){
    float y=x*x;
    return y*y*x;
}

vec3 roadMarking(float L,float V,float sum2,float visibility){
    const float alpha2=.378*.378;
    float h2=clamp((L+V)*(L+V)/max(1.e-8,sum2),0.,1.);
    float d=1.-(1.-alpha2)*h2;
    float D=alpha2/(3.14159265*d*d);
    float v=sqrt(alpha2+(1.-alpha2)*V*V);
    float l=sqrt(alpha2+(1.-alpha2)*L*L);
    float F=.04+.96*fifthPower(1.-.5*sqrt(sum2));
    float specular=.5*D*F/max(1.e-5,L*v+V*l);
    float entering=1.-.64*fifthPower(1.-L);
    float leaving=1.-.64*fifthPower(1.-V);
    vec3 fill=vec3(.565,.715,.825);
    vec3 beam=entering*leaving*vec3(1.44,1.58,1.76)+specular*vec3(1.12,1.45,1.6);
    return fill*leaving+beam*(L*visibility);
}

// Rolling contact accumulates along both landing directions. The threshold
// can be displaced from the start of usable pavement. Aiming distance is
// shortened on a short strip. All lengths are in the local strip frame.
float touchdown(Pavement strip){
    float distance=min(strip.local.y-(strip.strip==0?210.73:0.),strip.extent-strip.local.y);
    float scale=min(1.,strip.extent/1600.);
    return smoothstep(-16.,346.,distance/scale);
}

vec3 shadeRunway(Pavement strip,vec3 n,vec3 ray,float tape,float sunWeight){
    vec3 sun=sunlight.xyz;
    vec3 h=sun-ray;
    float sum2=dot(h,h);
    float L=clamp(dot(n,sun),0.,1.);
    float V=clamp(dot(n,-ray),0.,1.);
    float beam=L*sunWeight;
    vec2 p=strip.local;
    float load=touchdown(strip);
    // Long-run lateral wheel density. As the main wheels load up, the
    // highly polished zones straddle the axis and spread across the strip.
    vec2 track=exp2(-p.x*p.x*vec2(1./(4.15*4.15),1./(1.76*1.76)));
    float contact=dot(track,vec2(.156,.52)+load*vec2(1.37,-.80));

    // Each radiance term is in the same relative linear space as skyLight.
    // Material/illumination coefficients are effective for this lighting rig.
    float stone=azimuthDiffuse(L,V,sum2,.921);
    float polished=azimuthDiffuse(L,V,sum2,.986);
    vec3 body=vec3(.0813,.1009,.1183);
    vec3 direct=vec3(.240,.263,.297);
    vec3 road=body+(beam*(stone+polished*contact))*direct;
    if(tape>0.){
        float rolling=exp2(-p.x*p.x/(3.8*3.8));
        float covered=rolling*(.38+.35*load);
        road=mix(road,roadMarking(L,V,sum2,sunWeight),tape*(1.-covered));
    }
    return road;
}
#endif
