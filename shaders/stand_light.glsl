// Both the branch mesh and the projected canopy use the same local light
// and per-tree reflectance. Composite layers in camera radiance before
// applying the rotating propeller and windshield response.
// D65 factors from the alder and oak stem curves of Juola et al.
// The regional species labels indicate growth habit. These two hardwood
// spectra replace the pine colour shared by the generic branch shader.
vec3 hardwood(uint kind,float stem){
    vec3 mature=kind==1u?vec3(.166,.131,.094):vec3(.194,.152,.104);
    // Fine branches are darker than mature bark. Use the measured
    // spruce twig/stem brightness ratio to approximate this change.
    return mature*mix(.63,1.,stem);
}

vec3 woodLight(vec3 beam,vec3 sky,uint seed,float height){
    float age=float((seed>>19)&255u)/255.;
    vec3 tint=mix(vec3(.86,.95,1.),vec3(1.22,1.08,.91),age);
    // The survey stores the blocked projected sky at the centre of
    // this tree. Rescale the sampled horizon slope with branch height,
    // allowing for the finite distance between sampled and actual crown
    // edges. Direct sunlight has its own shadow map.
    float cover=float(seed>>27)/31.;
    float h=clamp(height,0.,1.);
    float depth=2.15-1.6*h;
    float blocked=cover*depth*depth/(1.-cover+cover*depth*depth);
    vec3 fill=vec3(1.15,1.14,1.66)*(1.-.94*blocked)*(.55+.6*h);
    // Reflected terrain light reaches low, exposed branches from below.
    // Enclosed trees see little lit ground through surrounding foliage.
    fill+=vec3(.54,.65,.49)*(1.-blocked)*(1.-.65*h);
    return tint*(vec3(3.20,2.9,1.98)*beam+fill*sky);
}
float standNoise(vec2 p){
    return fract(52.9829189*fract(dot(p,vec2(.06711056,.00583715))));
}
