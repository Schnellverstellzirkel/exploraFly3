#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Clear Hill Country daylight. Partition the apparent column by the
// number of scattering events. The long slant saturates into a diffuse
// horizon while the first orders retain a directional solar aureole.
// All sources are fitted scene-linear radiances, prior to the glazing.
vec3 daylight(float mu,float elevation) {
    float broad=1./(1.+11.68*(1.-mu));
    float high=exp2(-max(observer.z,0.)/3400.);
    float rise=max(elevation,0.);
    float tau=.155*high*inversesqrt(.0008+rise*rise);
    float incident=exp(-tau);
    float first=tau*incident;
    float layer=1.-incident-first;
    float phase=.84+.26*mu*mu;
    float back=(1.-mu)*(1.-mu);
    vec3 ambient=vec3(.333,.563,.409)+vec3(.215,.094,.325)*back/(.64+back);
    vec3 sky=vec3(.071,.224,.506)*(incident*phase)
            +vec3(.022,.378,.635)*first+ambient*layer;
    sky+=vec3(.005,.145,.658)*(.5*tau*first);
    sky+=mix(vec3(.005,.096,.540),vec3(.02,1.37,4.34),layer)*broad*broad;
    return sky+vec3(0.,6.34,5.8)*layer*forwardLobe(mu,33.63);
}

vec3 skyLight(vec3 dir) {
    float mu=clamp(dot(dir,sunlight.xyz),-1.,1.);
    float beam=1./(1.+352.*(1.-mu));
    return daylight(mu,dir.z)+vec3(4.5,4.2,3.8)*beam*beam;
}

AirColumn fieldAir(vec3 dir, float distanceMetres) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    float forward = forwardLobe(mu, 12.);
    float height = observer.z + dir.z * distanceMetres;
    vec3 dome = vec3(.063,.105,.287) + vec3(.454,1.228,1.448)*forward;
    vec3 dust = vec3(.077,.163,.210) + vec3(1.47,1.917,1.880)*forward;
    vec2 column = vec2(columnDensity(observer.z,height,1./4500.),
                       columnDensity(observer.z,height,1./340.));
    vec2 loss = vec2(.00042,.00027)*column;
    float total = loss.x+loss.y;
    // Average transmission over clearer and dustier paths. At field
    // level their weighted extinction matches the measured short path.
    float clearFraction=.31+.44*(1.-column.y);
    vec2 routes=exp2(-distanceMetres*total*vec2(1.31,.31));
    float tr=mix(routes.x,routes.y,clearFraction);
    vec3 source = mix(dome,dust,loss.y/max(total,1.e-12));
    // Local diffuse ground return subtends a shrinking solid angle.
    // Approximate higher orders by the common sky source, with the
    // leading cubic term of the higher-order contribution at low depth.
    float depth=.000202*distanceMetres*column.x;
    source+=vec3(.086,.126,.112)*column.y/(1.+1.66*depth*depth);
    float closure=1.-exp2(-.0267*depth*depth*depth);
    source=mix(source,daylight(mu,dir.z),max(0.,closure));
    return AirColumn(source*(1.-tr),tr);
}

vec3 aerialPerspective(vec3 radiance, vec3 dir, float distanceMetres) {
    return transmit(fieldAir(dir,distanceMetres),radiance);
}

vec4 interpolatedAir(vec3 relative) {
    float distanceMetres=length(relative);
    AirColumn path=fieldAir(relative/max(.0001,distanceMetres),distanceMetres);
    return vec4(path.inscatter,path.through);
}
#endif
