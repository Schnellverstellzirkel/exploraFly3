#ifndef FLY_GRASS_GLSL
#define FLY_GRASS_GLSL
// Include after scene.glsl and stone.glsl. Registered scan, Poly Haven CC0.
// See research/regions/README.md for the integrated lighting model.
#ifdef MIRRORED
layout(binding=20) uniform sampler2DArray grassScan;
#else
layout(binding=25) uniform sampler2DArray grassScan;
#endif

struct Pasture {
    vec3 albedo;
    vec3 ratio;  // Modulation for users supplying their own linear albedo.
    vec3 normal;
    float direct;
    float sky;
};

// Ross-Thick phase and its cosine-weighted integral over an isotropic sky.
// Returned multipliers act on the conventional diffuse direct and sky terms.
vec2 grassResponse(float nl,float nv,float lv,float cover) {
    float x=lv*lv;
    float phase=.9997538+x*(.5077482+x*(.0068961+x*.0540047));
    float angle=phase/max(.04,nl+nv)-.78539816;
    float hemi=(1.5664215+nv*(46.095286-nv*50.77705))/
               (1.+nv*(37.796742+nv*96.70854));
    float v=(.0580/.1306)*cover;
    return (1.+v*vec2(angle,hemi))/(1.+.1891844*v);
}

// Join unrelated samples along equilateral triangles in metres. Squared-
// weight normalization keeps the measured slope variance at joins.
vec4 grassField(vec2 uv,float lod,float layer) {
    vec4 mean=vec4(128.,128.,layer==2.?128.:96.,128.)/255.;
#ifdef MIRRORED
    return textureLod(grassScan,vec3(uv,layer),lod)-mean;
#else
    vec2 cell=vec2(uv.x-.577350269*uv.y,1.15470054*uv.y);
    ivec2 i=ivec2(floor(cell));
    vec2 r=fract(cell);
    bool top=r.x+r.y>1.;
    if(top)r=1.-r;
    vec3 b=vec3(1.-r.x-r.y,r);
    b=b*b*(3.-2.*b);
    b*=inversesqrt(dot(b,b));
    vec4 a=textureLod(grassScan,vec3(uv+shift(i+ivec2(top)),layer),lod);
    vec4 s=textureLod(grassScan,vec3(uv+shift(i+ivec2(!top,top)),layer),lod);
    vec4 t=textureLod(grassScan,vec3(uv+shift(i+ivec2(top,!top)),layer),lod);
    return (a-mean)*b.x+(s-mean)*b.y+(t-mean)*b.z;
#endif
}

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

Pasture pasture(vec3 p,vec3 macro,vec3 V,float footprint,float vigor,float wetness) {
    // All coordinates are fixed in the world. The 256 m phase wrap of the
    // integrated wind spans exactly one gust period along both axes.
    vec3 n=macro;
    vec3 ratio=vec3(1.);
    float growth=clamp(vigor,0.,1.);
    if(footprint<64.) {
        vec2 xy=mod(p.xy,40960.)-20480.;
        float nv=max(.05,dot(macro,V));
        float mpp=footprint*max(1.,.424264/nv);
        float lod=log2(max(.01,2.*mpp));
        // Detrended ground and canopy above 0.5 m, same normalized moment
        // encoding as the sub-metre scan. Both layers share one descriptor.
        vec4 field=grassField(xy*(1./256.),lod,1.);
        float y=max(.15,1.+field.b*(255./96.));
        float g=field.a*(255./384.);
        vec2 slope=field.rg*((255./128.)/y);
        ratio=y*(1.+vec3(-1.543924,.598632,-1.383707)*g);
#ifndef MIRRORED
        if(footprint<4.) {
            float wake=1.-smoothstep(.75,4.,footprint);
            vec2 bend=grassBend(xy,lod);
            slope-=.10*growth*bend*wake;
            if(footprint<1.25) {
                // Shift the visible tips of the sward, keeping roots fixed.
                vec2 sampleUv=(xy-bend*(.06*growth))*(1./2.5);
                // A bilinear footprint has variance P²/6. Match the box
                // pixel's P²/12 with a half-octave offset at the fine scale.
                vec4 blades=grassField(sampleUv,lod+6.17807191,0.);
                float micro=max(.15,1.+blades.b*(255./96.));
                ratio*=micro*(1.+vec3(-1.543924,.598632,-1.383707)*blades.a*(255./384.));
                slope+=blades.rg*((255./128.)/micro);
            }
        }
#endif
        vec3 grad=vec3(slope,0.);
        n=normalize(macro+grad-macro*dot(macro,grad));
    }
    // Approximate visible-band endmembers transformed via the measured
    // grass response from research/plots/colour.py to D65 linear sRGB.
    vec3 mean=mix(vec3(.068449,.054874,.023955),vec3(.039324,.046434,.006915),growth);
    vec3 albedo=mean*ratio*(1.-.20*clamp(wetness,0.,1.));
    vec2 response=grassResponse(max(0.,dot(n,sun.xyz)),max(0.,dot(n,V)),
                                dot(sun.xyz,V),growth);
    return Pasture(albedo,ratio,n,response.x,response.y);
}
#endif
