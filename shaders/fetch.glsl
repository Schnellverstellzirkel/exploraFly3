vec2 waveUv(int i,vec2 offset) {
    vec4 band=waterBands[i];
    mat2 orientation=mat2(band.xy,vec2(-band.y,band.x));
    return transpose(orientation)*offset*band.z+waterPhase[i].xy+.5/128.;
}

vec4 waveMoments(float shift,float logSpeed,bool slopes) {
    float x=clamp(min(60.+3.5*shift,114.+8.*shift),0.,63.);
    float y=clamp(18.+9.*logSpeed,0.,23.)+(slopes?120.:96.);
    return textureLod(waterOptics,(vec2(x,y)+.5)/vec2(64.,waterRows),0.);
}

vec4 waveGain(vec2 cell,WaterSite site,bool slopes) {
    float speed=site.wind*length(breeze.xy);
    float u=speed/4.8;
    // At fixed U*fetch the JONSWAP lobe keeps its shape. The second
    // dimension accounts for energy lost to viscosity before saturation.
    float shift=log2(max(.00001,u*site.reach*site.reach));
    float logSpeed=log2(max(.00001,u));
    vec4 gain=waveMoments(shift,logSpeed,slopes);
    float height=.42945*exp2(.556667*shift+.33*logSpeed);
    float limit=min(1.,.55*depthAt(site)/max(height,.0001));
    if(slopes) {
        // Gusts act fastest on the shortest waves. Advect an independent
        // turbulence field at the measured neutral wind in world metres.
        vec2 xy=cell*grid.eye.w-1.16*options.x*breeze.xy;
        float gust=1.+.3403*(landNoise(xy/60.)-.5);
        float delta=log2(gust);
        vec4 instant=waveMoments(shift+delta,logSpeed+delta,true);
        // First-order relaxation at Plant's input rate. Use the 150 m
        // gust and representative k=.9, 6, 26, 125 radians per metre.
        vec4 response=vec4(.000032,.000550,.004951,.049487)*speed*speed;
        gain=mix(gain,instant,response*inversesqrt(1.+response*response));
        // Pressure-driven wrinkles below the onset of regular waves.
        // Perrard et al. eq. 5.6, relative to RMS height of band 3.
        float friction=.0305*speed*gust;
        float wrinkle=.2636*friction*sqrt(friction);
        gain.w=max(gain.w,wrinkle);
    }
    return gain*(min(1.,speed/1.2)*limit);
}
