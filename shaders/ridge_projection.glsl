vec4 projectRidge(vec4 q) {
    vec2 xy=q.xy;
    if(q.w>0.)xy+=warp(q.xyz,q.w);
    vec3 v=vec3(xy,q.z-grid.eye.z);
    return vec4(dot(lens.right.xyz,v)/lens.right.w,
                dot(lens.up.xyz,v)/lens.up.w,
                .5+.5*dot(lens.forward.xyz,v)/lens.forward.w,1.);
}
