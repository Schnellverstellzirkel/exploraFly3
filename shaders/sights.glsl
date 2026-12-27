// Parallel clear plate in air, uncoated crown-glass proxy. Sum the
// incoherent bounces before averaging the two polarizations. For each
// intensity r, R = 2r/(1+r). Combining both fractions needs one divide.
float sightReflectance(float absNoV){
    const float eta2=1.5168*1.5168, k=eta2-1.;
    float c2=absNoV*absNoV;
    float s=2.*c2+k, p=(eta2*eta2+1.)*c2+k;
    return 1.-absNoV*sqrt(c2+k)*((p+eta2*s)/(p*s));
}

#ifndef SIGHT_FRESNEL_ONLY
#include "../engine/sights_layout.inc"
// Most reflected rays hit the deck beneath the plate. Intersect its
// tangent plane in aircraft space and reflect in the two lens crowns.
// Only rays missing the casting sample the exterior in their first direction.
vec3 sightReflection(vec3 reflected){
    mat3 basis=bodyAxes();
    vec3 ray=transpose(basis)*reflected;
    float t=min(1.,(localPos.z-sightLensZ)/max(-ray.z,.0001));
    vec2 p=localPos.xy+t*ray.xy;
    vec2 q=vec2(abs(p.x)-sightLensX,p.y-sightLensY);
    float d=dot(q,q)-sightLensRadius*sightLensRadius;
    q.x*=sign(p.x);
    float w=max(1.e-6,.5*fwidth(d));
    float lensCoverage=1.-smoothstep(-w,w,d);
    const float gradient=sightLensSlope/sightLensRadius;
    vec3 n=basis*normalize(vec3(q*(gradient*lensCoverage),1.));
    vec3 bounce=reflect(reflected,n);
    // Integrate slope variance over a square pixel. Differentiate the
    // hit position directly, since coverage already contains fwidth.
    vec2 dx=dFdx(p),dy=dFdy(p);
    float variance=(dot(dx,dx)+dot(dy,dy))*(gradient*gradient/12.)*lensCoverage;
    float a=mix(.63,.172,lensCoverage);
    float rough=sqrt(sqrt(min(1.,a*a*a*a+min(variance,.16))));
    // Same cast metal and polished optical glass as the cockpit pass,
    // precombining the diffuse and normal-incidence reflection terms.
    vec3 diffuse=mix(vec3(.0213,.0248,.0275),vec3(.0044,.0088,.0095),lensCoverage);
    vec3 f0=mix(vec3(.0350,.0354,.0356),vec3(.0263,.0457,.049),lensCoverage);
    // Sample the sun on the horizontal lens deck. The plate's own face
    // points down into the cockpit and has a different shadow receiver.
    vec3 hit=relative+t*reflected;
    float z=grid.eye.z+hit.z;
    float vis=aircraftSun(aircraftMap,hit,n);
    // Keep derivative-based filtering above the varying hit test.
    if(ray.z>=0. || abs(p.x)>sightHalfWidth || p.y<sightRear || p.y>sightFront)
        return environment(reflected,.09);
    vis*=cloudLight(hit.xy,z)*airLight(occlusion,gridPoint(grid,hit.xy),z);
    vec3 ground=vec3(.057,.062,.047)*max(0.,sun.z)/pi;
    float clearSky;
    vec3 diffuseSky=cloudAmbient(hit.xy,z,clearSky);
    vec3 hemi=ground*(.5-.5*n.z)+incidentSky(n,diffuseSky,clearSky);
    vec3 light=hemi*diffuse+environment(bounce,rough)*f0;
    float nl=dot(n,sun.xyz);
    if(nl>0.)light+=direct.rgb*(vis*nl)*(diffuse/pi+specular(n,-reflected,f0,rough));
    return light;
}
#endif
