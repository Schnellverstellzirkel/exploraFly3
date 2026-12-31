// Ice flow need not be steep. Use a longitudinal and transverse chart,
// weighted between fixed compass directions. Rotating a world coordinate
// by the local slope would stretch neighbouring cracks kilometres apart.
vec4 iceChart(vec3 p,vec2 flow,float lod,out float sediment) {
    vec2 across=vec2(-flow.y,flow.x);
    vec2 st=vec2(dot(p.xy,across),dot(p.xy,flow)-.62*p.z);
    vec2 uv=st/vec2(356.,112.);
    vec4 r=textureLod(geologyLayers,uv,lod)-.5;
    // The long joints in the generated solid field run across the flow.
    // The normal and the cavity signal share a filter and a phase.
    vec3 slope=vec3(across*(.56*r.r)+flow*(1.46*r.g),-.9052*r.g);
    // Supraglacial debris and shallow runnels stretch down-glacier.
    // The compressed cross-flow axis gets its own, wider filter.
    vec2 trail=vec2(st.y,st.x+.135*st.y+2.7*r.a);
    vec4 vein=textureLod(geologyLayers,trail/vec2(349.,97.)+vec2(.7,.34),lod+.4)-.5;
    sediment=vein.b+.33*vein.a;
    slope.xy+=across*(.41*vein.g);
    return vec4(slope,r.b+.32*r.a);
}

// Returns the fraction optically obscured by walls. These are resolved
// changes in slope and path length, with no view-dependent light source.
float iceFracture(vec3 p,vec2 fall,float footprint,float activity,
                  inout vec3 slope,inout vec3 diffuse) {
    if(dot(fall,fall)<1.e-8)return 0.;
    float turn=abs(fall.x)<1.e-6?4.*sign(fall.y):atan(fall.y,fall.x)*(8./3.14159265);
    float base=floor(turn);
    float angle=base*(3.14159265/8.);
    vec2 direction=vec2(cos(angle),sin(angle));
    const mat2 stepAngle=mat2(.92387953,.38268343,-.38268343,.92387953);
    vec2 next=stepAngle*direction;
    float lod=log2(max(.01,7.2*footprint));
    float left,right;
    vec4 a=iceChart(p,direction,lod,left);
    vec4 b=iceChart(p,next,lod,right);
    float t=smoothstep(.04,.96,turn-base);
    vec2 weights=normalize(vec2(1.-t,t));
    vec4 profile=weights.x*a+weights.y*b;
    float dirt=dot(weights,vec2(left,right));
    float load=smoothstep(.14,.37,-dirt);
    float gap=smoothstep(.07,.34,-profile.a);
    float seam=gap*activity;
    // In the blue-grey bulk the longer return path preferentially loses
    // red. The deep part of a gap also sees less sky in all channels.
    diffuse*=max(.18,1.+activity*(.86*profile.a+.25*dirt+.135-.46*load));
    diffuse*=1.-seam*vec3(.72,.49,.39);
    slope+=profile.xyz*activity*(1.+1.38*gap);
    return seam;
}

// Paired, directional relief and visible reflectance. The four channels of
// the joint field contain gradients, filtered light and relative height.
// Stretch the drift axis and take a second scale only when resolvable.
void snowDrift(vec2 xy,float footprint,float amount,inout vec3 slope,inout vec3 diffuse) {
    const mat2 wind=mat2(.82,.5723635,-.5723635,.82);
    vec2 st=xy*wind;
    float lod=log2(max(.01,13.4*footprint));
    vec4 drift=textureLod(geologyLayers,st/vec2(264.,55.),lod)-.5;
#ifndef MIRRORED
    if(footprint<2.8) {
        vec2 uv=st/vec2(39.,8.6)+.072*drift.ba;
        vec4 furrow=textureLod(geologyLayers,uv,lod+2.72)-.5;
        drift+=furrow*(.77*(1.-smoothstep(.41,2.8,footprint)));
    }
#endif
    slope.xy+=wind*(drift.rg*vec2(.24,.83))*amount;
    float trough=clamp(.32*drift.b+.132*drift.a,-.21,.1);
    diffuse*=1.+trough*vec3(1.,.89,.78)*amount;
}
