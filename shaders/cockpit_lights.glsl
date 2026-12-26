#include "cockpit_lamps.inc"
// Scene RGB is normalized to the engine's extraterrestrial solar beam.
// Map photometric luminance back to that domain with a unit-Y tint.
const vec3 photopic=vec3(.2126,.7152,.0722);
const float solarLux=133100./dot(photopic,vec3(1.,.982,.965));
const vec3 redFilter=vec3(1.,.017,.003);
const vec3 redLamp=redFilter/dot(redFilter,photopic);
const vec3 excited=vec3(1.,.269,.014);
const vec3 amberInk=excited/dot(excited,photopic);

// Flood pattern, incidence and inverse-square falloff for a small shaded
// emitter. The finite radius regularises distances at the lamp fitting.
float fixture(vec3 n,vec3 lens,vec3 target) {
    vec3 d=lens-localPos;
    float r2=dot(d,d);
    d*=inversesqrt(max(r2,1.e-8));
    float cone=max(0.,dot(d,normalize(lens-target)));
    return cone*cone*max(0.,dot(n,d))/(.0004+r2);
}

vec3 localLight(vec3 n,vec3 diffuse,int id,vec3 skyFlux) {
    float illuminance=dot(skyFlux,photopic)*(pi*solarLux);
    // Duplicate the dimmer action automatically until manual instrument
    // lighting is available. Red and ultraviolet floods are off by day.
    float dimmer=1.-smoothstep(10.,240.,illuminance);
    if(material==LIGHT) {
        if(id==11)return redLamp*(dimmer*(30./solarLux));
        if(id==12)return vec3(.022,.007,.21)*(dimmer/solarLux);
    }
    if(dimmer<=0.)return vec3(0.);
    vec3 bodyN=transpose(bodyAxes())*n;
    float red=0.,uv=0.;
    for(int k=-1;k<=1;k+=2) {
        float s=float(k);
        red+=.0062*fixture(bodyN,vec3(WYVERN_BROW(s)),vec3(WYVERN_BROW_TARGET(s)));
        red+=.0329*fixture(bodyN,vec3(WYVERN_SHELF(s)),vec3(WYVERN_SHELF_TARGET(s)));
        if(material==DIAL)
            uv+=.0065*fixture(bodyN,vec3(WYVERN_ARCH(s)),vec3(WYVERN_ARCH_TARGET(s)));
    }
    // The non-visible band contributes through fluorescent markings only.
    float ink=clamp(1.6*diffuse.g+4.*max(diffuse.g-diffuse.r,0.)-.056,0.,1.);
    return (dimmer/solarLux)*(redLamp*(red/pi)*diffuse+amberInk*(uv*ink));
}
