#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Exponential density above a spherical Earth. Interpolate the reciprocal
// of the slant column between its finite tangent and its zenith value.
// The tangent scales as sqrt(pi*R/(2*H)) and its reciprocal has slope
// 2/pi. Components use 4.9 km and 32 m density scale heights.
vec2 skyColumn(float elevation) {
    float z=max(elevation,0.);
    vec2 column=vec2(.1406,.0144)*exp2(-max(observer.z,0.)*vec2(1./3400.,1./22.18));
    vec2 reciprocal=.64*z+sqrt(.1296*z*z+vec2(.0004901,.000003198));
    return column/reciprocal;
}

// Effective scene-linear RGB sources under the local sun. Split out
// first-order scatter in the dry surface layer. The two paths share
// extinction and converge to the same diffuse source on long slants.
vec3 daylight(float mu,float elevation) {
    vec2 slant=skyColumn(elevation);
    float tau=slant.x+slant.y;
    float incident=exp(-tau);
    float first=tau*incident;
    float layer=1.-incident-first;
    float phase=.84+.26*mu*mu;
    float back=(1.-mu)*(1.-mu);
    vec3 ambient=vec3(.316,.517,.513)+vec3(.263,.070,.072)*back/(.64+back);
    vec3 beam=vec3(.8,10.207,13.382)*forwardLobe(mu,36.);
    vec3 thin=vec3(.056,.245,.525)*phase+vec3(.944,.892,1.117)*slant.y;
    vec3 orders=vec3(.012,.304,.648)+vec3(.0075,.198,.2845)*tau;
    return incident*thin+first*orders+layer*(ambient+beam);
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
    float depth=.000202*distanceMetres*column.x;
    source+=vec3(.086,.126,.112)*column.y/(1.+1.66*depth*depth);
    // The paths with just one extinction event retain a directionally
    // resolved solar lobe and local ground bounce. Reuse each route's
    // transmittance for its probability tau*exp(-tau). The remaining
    // scattered energy sees a wider phase and the blue sky.
    float p1=.69314718*distanceMetres*total*mix(1.31*routes.x,.31*routes.y,clearFraction);
    float scattered=1.-tr;
    vec3 indirect=vec3(.113,.307,.490)+vec3(.192,.096,.088)*forwardLobe(mu,4.);
    vec3 air=p1*source+max(0.,scattered-p1)*indirect;
    // Share the sky source at long range with a cubic onset at low depth.
    float closure=1.-exp2(-.0267*depth*depth*depth);
    air=mix(air,scattered*daylight(mu,dir.z),max(0.,closure));
    return AirColumn(air,tr);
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
