vec3 localBeam(vec3 p){
    vec2 xy=vec2(dot(p,bedX.xyz)+bedX.w,dot(p,bedY.xyz)+bedY.w);
    return vec3(xy,.5+dot(p,sun.xyz)*(1./48.));
}

#ifndef SUN_MAP_CAST
layout(binding=35) uniform sampler2D plantShade;
float smallSun(vec3 point) {
    if(forestBed.w==0.||dot(point,point)>=64.)return 1.;
    vec3 s=localBeam(point);
    vec2 uv=.5+.5*s.xy;
    vec2 inv=1./vec2(textureSize(plantShade,0));
    // Four bilinear depth tests. Broaden the footprint slightly as
    // the circular solar disk projects across an elevated blade.
    vec4 z=textureGather(plantShade,uv);
    float gap=max(max(z.x,z.y),max(z.z,z.w))-s.z;
    if(gap<.000089)return 1.;
    vec2 off=inv*(.44+clamp(23.*gap,0.,.68));
    float result=0.;
    for(int k=0;k<4;++k){
        vec2 tap=uv+vec2((k&1)==0?off.x:-off.x,k<2?off.y:-off.y);
        vec2 w=fract(tap/inv-.5);
        vec4 cut=smoothstep(vec4(.000089),vec4(.00027),textureGather(plantShade,tap)-s.z);
        vec2 row=mix(cut.wx,cut.zy,w.x);
        result+=mix(row.x,row.y,w.y);
    }
    return 1.-.21*result*(1.-smoothstep(5.5,8.,length(point)));
}
#endif
