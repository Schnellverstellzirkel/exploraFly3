#ifndef FLY_AIRFIELD_LIGHT
#define FLY_AIRFIELD_LIGHT
#include "scattering.glsl"

// Exponential density above a spherical Earth. Near a tangent, the
// reciprocal of the slant column approaches sqrt(2*H/(pi*R)). At the
// zenith it approaches one. Fit the transition for scales 4905 and 32 m.
vec2 skyColumn(float elevation) {
    const vec2 halfHeight=vec2(3400.,22.18);
    const vec2 vertical=vec2(.1406,.0144);
    const vec2 curvature=vec2(.0004901,.000003198);
    float z=abs(elevation);
    float h=max(observer.z,0.);
    vec2 column=vertical*exp2(-h/halfHeight);
    vec2 reciprocal=.655*z+sqrt(.345*.345*z*z+curvature);
    vec2 up=column/reciprocal;
    if(elevation>=0.)return up;
    // The local horizon can be above the apparent skyline. Reflect the
    // missing arc about its tangent and stop the density at field level.
    float q=z*z;
    float tangent=max(0.,h-(6371000.+h)*q*(.5+.125*q));
    return (2.*vertical*inversesqrt(curvature))*exp2(-tangent/halfHeight)-up;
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

// Integral of a well-mixed base transitioning into the free atmosphere.
// Density is (1 + (z/H)^2)^(-3/2), normalized to one at the runway.
// Its primitive z / sqrt(1+(z/H)^2) totals H over the positive half-line.
float mixedAir(float start,float end) {
    vec2 h=max(vec2(0.),vec2(start,end))*(1./220.);
    vec2 den=inversesqrt(1.+h*h);
    vec2 y=h*den;
    float product=den.x*den.y;
    // Rationalize the divided difference, including a horizontal ray.
    return product*product*(h.x+h.y+1.e-8)/(y.x+y.y+1.e-8);
}

AirColumn fieldAir(vec3 dir, float distanceMetres) {
    float mu = clamp(dot(dir, sunlight.xyz), -1., 1.);
    float forward = forwardLobe(mu, 12.);
    float height = observer.z + dir.z * distanceMetres;
    vec3 dome = vec3(.063,.105,.287) + vec3(.454,1.228,1.448)*forward;
    vec3 dust = vec3(.077,.163,.210) + vec3(1.47,1.917,1.880)*forward;
    vec2 column = vec2(columnDensity(observer.z,height,1./3400.),
                       mixedAir(observer.z,height));
    // Half-value lengths match both the short-path extinction at the
    // runway and the sky's integrated vertical optical depth of .155.
    float total=dot(vec2(.0000153,.0006747),column);
    // Average transmission over clearer and dustier paths. Their mean
    // extinction stays fixed while contrast falls above the mixed layer.
    const float clearFraction=.31;
    vec2 rates=1.+vec2(.31,-.69)*column.y;
    vec2 routes=exp2(-distanceMetres*total*rates);
    float tr=mix(routes.x,routes.y,clearFraction);
    // Preserve the calibrated ground-level source ratio of 27 to 42.
    float dustLight=.27*column.y/max(1.e-12,dot(vec2(.42,.27),column));
    vec3 source=mix(dome,dust,dustLight);
    // Local diffuse ground return subtends a shrinking solid angle.
    float depth=.000202*distanceMetres*column.x;
    source+=vec3(.086,.126,.112)*column.y/(1.+1.66*depth*depth);
    // The paths with just one extinction event retain a directionally
    // resolved solar lobe and local ground bounce. Reuse each route's
    // transmittance for its probability tau*exp(-tau). The remaining
    // scattered energy sees a wider phase and the blue sky.
    vec2 first=.69314718*distanceMetres*total*(rates*routes);
    float p1=mix(first.x,first.y,clearFraction);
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
