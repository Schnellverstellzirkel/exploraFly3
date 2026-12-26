// Directional transmission beneath resolved tree crowns. The snapped light
// projection remains fixed between updates. Fade inside the overlap area.
layout(binding=31) uniform sampler2D groveMap;
float groveWeight(vec3 point) {
    return groveCentre.w*(1.-smoothstep(80.,143.,length(point)));
}
float groveSun(vec3 point,float weight) {
    if(weight<=0.)return 1.;
    vec3 d=point-groveCentre.xyz;
    vec2 uv=vec2(dot(groveX.xyz,d),dot(groveY.xyz,d))*.5+.5;
    float z=.5+dot(d,sun.xyz)*groveX.w;
    float stepUv=groveY.w;
    vec2 o=stepUv*vec2(.51,.21);
    float blocked=blocker(groveMap,uv+o,z)+blocker(groveMap,uv-o,z);
    o=vec2(-o.y,o.x);
    blocked+=blocker(groveMap,uv+o,z)+blocker(groveMap,uv-o,z);
    // Foliage transmits some direct light even inside an opaque sample.
    return 1.-weight*(.92*.25)*blocked;
}
