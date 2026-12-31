struct Ripples { vec2 slope; float unresolved; float alongShare; vec2 pos; float mpp; float crest; float breaker; };

// Product rule for the gradient of sum w_i h_i in band coordinates.
// Matches p=4 C1 hex weights v = b^2(b^2 + 2 b_x b_y b_z).
vec2 phaseSlope(WavePatch a,vec3 h) {
    vec3 b=a.b;
    vec3 b2=b*b;
    vec3 r=h-a.w*dot(a.w,h);
    vec3 g=(4.*b*(b2+b.x*b.y*b.z))*r+2.*b.yzx*b.zxy*dot(r,b2);
    return vec2(g.y-g.x,(2.*g.z-g.x-g.y)*.57735026919)*(a.invNorm*a.scale);
}

Ripples ripples(vec2 p,float mpp,vec4 gain) {
    // Per-band along-wind slope variance fractions and reference RMS heights (m)
    // of the 4.8 m/s Donelan-Banner + Horvath spectrum (L = 216, 36, 6, 1 m).
    const vec4 bandAlong=vec4(.9182,.8112,.7318,.7089);
    const vec4 bandHeightRms=vec4(.135015,.034733,.005978,.000894);
    vec2 g=vec2(0.);
    float variance=0.,alongVar=0.,crestSum=0.,crestNorm=0.,breakSum=0.,breakNorm=0.;
    for(int i=0;i<4;i++) {
        vec4 band=waterBands[i]; // cos, sin, reciprocal period, mean-square slope
        float lod=log2(max(1.e-6,mpp*128.*band.z));
        float amp=gain[i];
        if(lod>=5.||amp==0.){
            float v=band.w*amp*amp;
            variance+=v;
            alongVar+=v*bandAlong[i];
            continue;
        }
        mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
        WavePatch a=wavePatch(i,p);
        vec4 x=textureLod(sea,vec3(a.uv0,i),lod);
        vec4 y=textureLod(sea,vec3(a.uv1,i),lod);
        vec4 z=textureLod(sea,vec3(a.uv2,i),lod);
        vec3 heights=vec3(x.x,y.x,z.x);
        vec2 s=x.yz*a.w.x+y.yz*a.w.y+z.yz*a.w.z+phaseSlope(a,heights);
        vec3 residual=vec3(x.w-dot(x.yz,x.yz),y.w-dot(y.yz,y.yz),z.w-dot(z.yz,z.yz));
        float local=max(0.,dot(a.w*a.w,residual));
        float w=1.-smoothstep(3.,5.,lod);
        g+=orientation*s*(w*amp);
        float v=amp*amp*(mix(band.w,local,w)+w*(1.-w)*dot(s,s));
        variance+=v;
        alongVar+=v*bandAlong[i];
        // Dimensionless resolved wave-crest elevation (~N(0,1)) from the already
        // fetched FFT height samples (zero extra texture fetches).
        float hNorm=dot(a.w,heights)/bandHeightRms[i];
        float rmsS=sqrt(band.w);
        float cw=w*amp*rmsS;
        crestSum+=cw*hNorm;
        crestNorm+=cw*cw;
        // Gravity-wave breaking index (Bands 0-2: 216 m, 36 m, 6 m; excludes
        // 1 m capillary band 3 and Band 2 high-k slope pinpricks so whitecaps
        // form broad multi-metre breaking crests, never tiny pixel dots).
        if(i<3) {
            float bw=w*amp*(i==1?1.:(i==2?.42:.38));
            float steep=i==1?.32*(length(s)/max(rmsS,1.e-5)-1.15):0.;
            breakSum+=bw*(.82*hNorm+steep);
            breakNorm+=bw*bw;
        }
    }
    float crest=crestSum*inversesqrt(crestNorm+1.e-6);
    float breaker=breakNorm>1.e-6?breakSum*inversesqrt(breakNorm):-2.;
    return Ripples(g,variance,variance>1.e-12?alongVar/variance:.787,p,mpp,crest,breaker);
}
