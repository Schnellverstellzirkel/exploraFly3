// Four landscapeSeed values on the same integer lattice. Everything
// stays in map coordinates, including the vertical projections.
vec4 standMark(vec2 p){
    const uint a=0x9e3779b9u,b=0x85ebca77u;
    uvec2 v=uvec2(ivec2(floor(p)));
    uvec4 k=v.x*a+v.y*b+uvec4(0u,a,b,a+b);
    k=(k^(k>>16))*0x7feb352du;
    k=(k^(k>>15))*0x846ca68bu;
    return vec4((k^(k>>16))>>8)*(1./16777216.);
}

// Compact parabolic caps. The .29 offset and .70 maximum radius
// guarantee zero contribution from sites outside this cell's corners.
// Return standardized height, directional first moment and pigment.
vec3 crownLayer(vec2 p,vec2 light){
    vec4 r=standMark(p);
    vec4 x=fract(p).x-vec4(0.,1.,0.,1.)-.58*(fract(r*63.)-.5);
    vec4 y=fract(p).y-vec4(0.,0.,1.,1.)-.58*(fract(r*4095.)-.5);
    vec4 inv=1./(.48+.22*r);
    x*=inv;
    y*=inv;
    vec4 w=max(vec4(0.),1.-x*x-y*y)*(.2+1.6*fract(r*3571.));
    float h=dot(w,vec4(1.));
    vec2 g=vec2(dot(w,x),dot(w,y));
    return vec3(2.17*(h-.554),4.62*dot(light,g),5.17*dot(w,fract(r*373.)-.5));
}

vec3 crownChart(vec2 p,vec2 slope,vec3 k){
    const mat2 a=mat2(.8,.6,-.6,.8);
    const mat2 c=mat2(12./13.,-5./13.,5./13.,12./13.);
    // Let neighbouring trees share some exposure and spacing. Finer
    // clusters deform the larger lobes only while they are resolved.
    vec2 k0=p*.064;
    vec4 r=standMark(k0);
    vec2 f=smoothstep(vec2(0.),vec2(1.),fract(k0));
    vec4 w=vec4(1.-f.x,f.x,1.-f.x,f.x)*vec4(1.-f.y,1.-f.y,f.y,f.y);
    vec2 shift=vec2(dot(r,w),dot(fract(r*601.),w))-.5;
    float cohort=2.*(dot(fract(r*4095.),w)-.5);
    vec3 z=vec3(0.),y=vec3(0.);
    if(k.z>0.)z=k.z*crownLayer((a*a)*p*1.65,(a*a)*slope);
    if(k.y>0.)y=k.y*crownLayer(c*p*.61+.061*z.xz+.6*shift,c*slope);
    vec3 x=crownLayer(a*p*.1875+.081*y.xz+1.28*shift,a*slope);
    vec3 field=k.x*x+y+z;
    field.y=(.83*field.x+.60*field.y)*inversesqrt(.6889+.36*dot(slope,slope));
    field.y=.90*field.y+1.53*k.x*cohort;
    field.z=x.z;
    return field;
}

// Restore the spatial variation lost in the continuous stand response.
// See research/branches/atlas/windows.md for the aperture distributions.
void canopyRelief(vec3 p,vec3 V,vec3 L,float rawPitch,vec3 terrain,float d,
                  float cover,vec2 species,inout Botanical b,inout vec3 pigment){
    // Match Forest::drawBranches' range and the full outer atlas fade interval.
    float x=d/clamp(5.*d/max(.001,rawPitch),1200.,4000.);
    if(rawPitch>=4.||x<=.62)return;
    float layer=smoothstep(.62,1.,x);
    // Side views need upright crowns. Exclude degenerate projections
    // and blend the remaining independent charts at constant variance.
    vec3 W=normalize(max(vec3(.0),V*V*V*V-.015));
    float sec=1./max(.01,dot(terrain,V));
    W*=smoothstep(vec3(.02),vec3(.30),abs(terrain)*sec);
    float w2=dot(W,W);
    if(w2<=0.)return;
    layer*=min(1.,sqrt(w2));
    W*=inversesqrt(max(.0001,w2));
    // For screen-plane displacement e a tangent-plane hit moves by
    // e-V*(N.e)/(N.V). Average its squared projection into each chart.
    vec3 stretch=(.5*(1.-V*V)*sec+V*terrain)*sec;
    float pitch=rawPitch*sqrt(max(1.,dot(W*W,stretch)));
    if(pitch>=4.)return;
    vec3 aa=1.-smoothstep(vec3(.72,.4,.19),vec3(4.,1.8,.70),vec3(pitch));
    vec3 k=vec3(.68,.57,.46)*aa;
    vec3 slope=L-V;
    p.z*=.67;
    vec3 field=vec3(0.);
    for(int chart=0;chart<3;chart++){
        if(W[chart]<=0.)continue;
        vec2 u=chart==0?p.yz:chart==1?p.xz:p.xy;
        vec2 s=chart==0?slope.yz:chart==1?slope.xz:slope.xy;
        field+=W[chart]*crownChart(u,s,k);
    }
    // Include the cohort variance in the direct channel. The positive
    // tail of a single cap becomes important as the finer layers fade.
    // Remove its leading skew before approximating the normal CDF.
    float variance=dot(k,k);
    vec2 variancePair=vec2(.81*variance+.4306*k.x*k.x,variance);
    vec2 invDeviation=inversesqrt(max(vec2(1.e-6),variancePair));
    vec3 normalized=k*invDeviation.y;
    float skew=dot(normalized*normalized,normalized)*dot(W*W,W);
    vec2 u=field.yx*invDeviation;
    u+=vec2(.108,.12)*skew*(1.-min(vec2(9.),u*u));
    vec2 ranks=.5+.5*tanh(u*(.79788456+.0356774*u*u));
    // For a uniform rank U the attenuation U^((1-q)/q) has mean q.
    // Keep the integrated stand energy in expectation and gradually
    // lose contrast under minification.
    vec2 phase=botanicalPhase(dot(L,V));
    float clump=dot(phase,vec2(.1222,.0687)+species.x*vec2(.0455,-.003)+species.y*vec2(.0122,-.0063));
    float pBeam=clamp(b.beam.g/clump,.11,1.);
    vec2 gap=vec2(pBeam,.819-.319*cover);
    vec2 visibility=pow(max(vec2(.001),ranks),1./gap-1.)/gap;
    vec2 m=mix(vec2(1.),visibility,min(1.,1./invDeviation.y)*layer);
    b.beam*=m.x;
    b.sky*=m.y;
    pigment*=1.+.14*aa.x*layer*clamp(field.z,-1.8,1.8)*vec3(-.72,.24,-.58);
}
