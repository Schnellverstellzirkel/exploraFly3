#ifndef FLY_VALLEY_ICE
#define FLY_VALLEY_ICE
#include "cloudweather.glsl"

// A shallow ice layer above the field. Its footprint is fixed to the
// wind-sheared layer in world space. Integrate along a spherical chord
// to bound the horizontal run of a ray close to the tangent.
vec3 highSky(vec3 ray,vec3 sunImage){
    vec3 clear=skyLight(ray);
    float dz=9200.-observer.z;
    if(ray.z<=.015||dz<=0.)return clear+sunImage;
    const float top=6371000.+9200.;
    float x=ray.z*(top-dz);
    float c=dz*(2.*top-dz);
    float root=sqrt(x*x+c);
    float distanceMetres=c/(x+root);
    float slant=top/root;
    vec2 p=(observer.xy+distanceMetres*ray.xy)/cloudPeriod;
    float front=weatherNoise(p,ivec4(3,1,-1,5));
    float humid=smoothstep(.35,.76,front);
    p+=vec2(.044,-.026)*(front-.5);
    float streak=weatherNoise(p,ivec4(7,3,-17,11));
    p+=vec2(.008,.025)*(streak-.5);
    float thread=weatherNoise(p,ivec4(13,5,-27,29));
    // The projected thickness of a 135 m layer filters the crystal
    // trails at grazing incidence. A dry air column stays clear.
    float across=dot(ray.xy,vec2(-27.,29.))*(135./cloudPeriod)*slant;
    float fibres=.5+(thread-.5)*inversesqrt(1.+3.*across*across);
    float fill=smoothstep(.40,.82,mix(streak,fibres,.52));
    float ice=.041*humid*fill*slant*smoothstep(.015,.092,ray.z)*smoothstep(0.,260.,dz);
    float scatter=1.-exp(-ice);
    // Single scattering by a mostly forward phase, diffuse skylight
    // and transmission through the air below the ice.
    float mu=clamp(dot(ray,sunlight.xyz),-1.,1.);
    vec3 source=vec3(.30,.34,.38)+vec3(3.21,3.10,2.95)*forwardLobe(mu,29.);
    vec3 through=exp(-vec3(.120,.163,.234)*(distanceMetres/9200.));
    return clear+scatter*through*(source-.31*clear)+sunImage*(1.-scatter);
}
#endif
