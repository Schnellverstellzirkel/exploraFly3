struct Ripples { vec2 slope; float unresolved; };

Ripples ripples(vec2 p,float mpp,vec4 gain) {
    vec2 g=vec2(0.);
    float variance=0.;
    for(int i=0;i<4;i++) {
        vec4 band=waterBands[i]; // cos, sin, reciprocal period, mean-square slope
        float lod=log2(max(1.e-6,mpp*128.*band.z));
        float amp=gain[i];
        if(lod>=5.||amp==0.){variance+=band.w*amp*amp;continue;}
        mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
        vec2 uv=waveUv(i,p);
        vec4 r=textureLod(sea,vec3(uv,i),lod);
        float weight=1.-smoothstep(3.,5.,lod);
        g+=orientation*r.yz*(weight*amp);
        variance+=amp*amp*max(0.,mix(band.w,r.w,weight)-dot(r.yz,r.yz)*weight*weight);
    }
    return Ripples(g,variance);
}
