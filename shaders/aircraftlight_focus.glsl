// Magnify the cockpit in the existing light basis. Fix the centre to
// the aircraft so head motion and zoom cannot slide the sample grid.
// The full depth range stays intact for distant casters, including blades.
const float focusScale=7.;
vec2 cockpitProjection(vec2 uv) {
    vec3 anchor=.08*craft.forward.xyz+1.04*craft.up.xyz;
    vec2 shift=vec2(dot(anchor,lightX.xyz),dot(anchor,lightY.xyz));
    return (uv-.5-shift)*focusScale+.5;
}
