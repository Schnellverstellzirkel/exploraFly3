// Match the shutter-time stratification in rotorview-cast.frag. The ordinary
// two-by-two comparison keeps contact shadows sharp. In the moving volume a
// wider footprint estimates the probability of interception by a blade.
float movingOcclusion(sampler2D atlas,vec3 q,float size,float nl,vec2 rise,
                      vec4 depth,vec4 mask,vec2 f,float blocked) {
    float metre=1./(lightX.w*size);
    float travel=abs(craft.rotors.z)*.10471975512*lens.offset.z;
    float swept=.415*travel/metre;
    if(nl<=0.||swept<=3.)return blocked;

    // Conservative hull of both rows in orthographic light space.
    vec3 shaft=craft.forward.xyz;
    vec3 hub=lightSpace(craft.origin.xyz+4.9525*shaft);
    vec3 h=(q-hub)/lightX.w;
    if(dot(h.xy,h.xy)>4.16||h.z>2.04)return blocked;
    vec2 shift=vec2(dot(shaft,lightX.xyz),dot(shaft,lightY.xyz))/lightX.w;
    float z=dot(shaft,sun.xyz)/lightX.w;
    vec2 centre=floor(q.xy*size-.5)+1.;
    vec4 dx=vec4(0.,1.,1.,0.)-f.x,dy=vec4(1.,1.,0.,0.)-f.y;
    vec4 y=dot(shift,h.xy)+(dx*shift.x+dy*shift.y)*metre;
    // A light-space tap's stored depth reconstructs the axial location
    // of the blocker. Only a blocker in a blade slab can move this way.
    vec4 moving=mask*(1.-step(.126,abs(abs(y+(depth-hub.z)*z)-.2375)));
    vec2 row=mix(moving.wx,moving.zy,f.x);
    float local=mix(row.x,row.y,f.y);
    vec2 total=vec2(0.);
    for(int i=0;i<4;i++){
        vec2 shiftPx=vec2(i&1,i>>1)*2.-1.;
        vec4 sampleDepth=textureGather(atlas,(centre+shiftPx)/size);
        vec4 gate=(sampleDepth-q.z)*(size*nl)+dx*rise.x+dy*rise.y+dot(shiftPx,rise);
        vec4 taps=step(1e-8,sampleDepth)*smoothstep(.16,.32,gate);
        vec4 axial=y+dot(shiftPx,shift)*metre+(sampleDepth-hub.z)*z;
        vec4 blade=1.-step(.126,abs(abs(axial)-.2375));
        // Bilinearly interpolated 3x3 box, with no phase jumps at texel edges.
        vec2 xw=i%2==0?vec2(1.-f.x,1.):vec2(1.,f.x);
        vec2 yw=i<2?vec2(1.-f.y,1.):vec2(1.,f.y);
        vec4 w=xw.xyyx*yw.yyxx;
        total+=vec2(dot(taps,w),dot(taps*blade,w));
    }
    total/=9.;
    // Preserve the conditional static visibility where a local tap saw
    // past the rotor. Use the wider estimate in fully covered regions.
    float staticClear=clamp((1.-blocked)/max(.0001,1.-local),0.,1.);
    float visible=mix(1.-total.x,(1.-total.y)*staticClear,smoothstep(0.,.25,1.-local));
    return mix(blocked,1.-visible,smoothstep(3.,6.,swept));
}
