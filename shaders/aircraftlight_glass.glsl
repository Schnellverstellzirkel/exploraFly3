// Radius covers the actual hood and armoured panels for every sun angle.
const vec3 canopyCentre=vec3(0.,-.12,1.3);
const float canopyWidth=3.2;
vec3 paneCoordinates(vec3 delta) {
    vec2 uv=vec2(dot(delta,lightX.xyz),dot(delta,lightY.xyz))/lightX.w;
    return vec3(uv,dot(delta,sun.xyz))/canopyWidth+.5;
}
float paneTransmission(sampler2D panes,vec3 p) {
    vec3 q=paneCoordinates(p-wingCentre.xyz-bodyAxes()*canopyCentre);
    if(any(greaterThan(abs(q.xy-.5),vec2(.5)))||q.z>=1.)return 1.;
    vec2 gate=textureLod(panes,q.xy,0.).rg;
    return gate.y>q.z*gate.x ? 1.-gate.x : 1.;
}
