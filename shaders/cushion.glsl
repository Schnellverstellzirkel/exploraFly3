// Small shoots in the organic layer. The stand has already determined
// rooted area and colour. Only its sky access can change here.
void heathCushions(vec3 p,vec3 macro,float footprint,float amount,
                   float clump,inout vec4 stand,inout vec3 color,inout vec3 n) {
    // At arm's length the 2.5 m grass scan magnifies individual texels.
    // Resolve the same measured slopes and pigments at 0.84 mm instead.
    // Keep an integer number of periods in the 64 m local chart.
    const float cycles=149./64.;
    const vec4 mean=vec4(128.,128.,96.,128.)/255.;
    vec3 uv=p*cycles;
    float level=log2(max(.01,512.*cycles*footprint))-.30;
    vec4 x=textureLod(grassScan,vec3(uv.yz,0.),level)-mean;
    vec4 y=textureLod(grassScan,vec3(uv.zx,0.),level)-mean;
    vec4 z=textureLod(grassScan,vec3(uv.xy,0.),level)-mean;

    // Follow shelves round onto the walls. Accumulate the tangent
    // moments before dividing by their irradiance. Quadratic weight
    // normalisation retains the measured contrast at chart joins.
    vec3 w=smoothstep(.40,.79,abs(macro));
    w*=inversesqrt(dot(w,w));
    vec2 cover=x.ba*w.x+y.ba*w.y+z.ba*w.z;
    vec3 grad=vec3(y.g*w.y+z.r*w.z,x.r*w.x+z.g*w.z,x.g*w.x+y.r*w.y);
    float leaf=max(.18,1.+cover.x*(255./96.));

    // Groups of tips grow upward like the parent stand. Reuse its
    // projected sky integral and bent axis at 1/64 scale. They taper
    // away before the horizontal chart collapses on a vertical face.
    vec4 mat=heathField(p.xy*64.,footprint*64.)-vec4(0.,0.,.834,.487);
    mat*=smoothstep(.22,.62,macro.z);
    float high=max(.15,1.+.90*mat.b+.91*mat.a);
    float shade=high*max(.12,1.+1.45*(leaf-1.));
    float hue=.05*mat.a+.60*cover.y;
    // Litter collects under taller, more sheltered growth. Live tips
    // obscure it. The same openings admit skylight and low direct sun.
    float litter=clump*clamp(.60*stand.a+.80*(1.-stand.b)-1.6*hue,0.,1.);
    vec3 chroma=1.+vec3(-1.543924,.598632,-1.383707)*hue;
    chroma*=1.+vec3(.265,-.125,-.075)*litter;
    color*=mix(vec3(1.),shade*chroma,amount);
    stand.b=clamp(stand.b+.5*amount*mat.b,0.,1.);
    vec3 slope=vec3(mat.xy,0.)*1.55+grad*(2./leaf);
    n=normalize(n+(slope-macro*dot(macro,slope))*amount);
}
