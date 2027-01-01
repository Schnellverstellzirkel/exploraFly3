// First moment of a projected hemisphere, plus one lower-hemisphere
// return. The lower/upper ratio follows the two clump phase integrals at
// n.V=2/3 using the mean green coefficient of the three foliage types.
// Use the same surrounding reflectances as slopeFlux. The nearest
// branch pass has no land survey and uses the woodland value.
vec3 crownSky(vec2 xy,float height,vec3 V,float cover){
    float clear,groundSun;
    vec3 dome=cloudAmbient(xy,height,clear,groundSun);
    vec3 window=normalize(vec3((2./3.)*V.xy,1.));
    vec3 open=meanSky(window,dome,clear);
    vec3 rho=mix(vec3(.129,.123,.11),vec3(.062,.076,.034),cover);
    vec3 horizon=dome+direct.rgb*(max(sun.z,0.)*.318309886*groundSun);
    return open+rho*horizon*((1.-.29305*V.z)/(1.+.29305*V.z));
}
