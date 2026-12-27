#ifdef MIRRORED
layout(binding=20) uniform sampler2DArray grassScan;
#else
layout(binding=25) uniform sampler2DArray grassScan;
#endif

// The scan and the resolving geometric leaves share the same gust and
// quadratic drag law. xy is in metres relative to the island centre.
vec2 grassBend(vec2 xy,float lod){
    vec2 phase=(xy-breeze.zw)*(1./256.);
    float gust=textureLod(grassScan,vec3(phase,1.),clamp(lod,2.,7.)).a;
    // A 12 cm sward has about 15% of U10 at the tips (FAO-56).
    vec2 tip=breeze.xy*(.153*(1.+3.*(gust-128./255.)));
    float speed2=dot(tip,tip);
    return tip*(speed2*inversesqrt(max(speed2,1.e-6))/(1.44+speed2));
}
