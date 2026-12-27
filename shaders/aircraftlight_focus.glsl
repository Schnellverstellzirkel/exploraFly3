// Magnify the cockpit in the existing light basis. Fix the centre to
// the aircraft so head motion and zoom cannot slide the sample grid.
// The full depth range stays intact for distant casters, including blades.
// The outside close-up only needs the head and shoulders. Keep both
// projections rigid, independently of zoom or current pilot motion.
float focusScale() { return craft.origin.w>.5 ? 7. : 19.; }
vec2 cockpitProjection(vec2 uv) {
    vec2 axis=craft.origin.w>.5 ? vec2(.08,1.04) : vec2(-.21,1.42);
    vec3 anchor=axis.x*craft.forward.xyz+axis.y*craft.up.xyz;
    vec2 shift=vec2(dot(anchor,lightX.xyz),dot(anchor,lightY.xyz));
    return (uv-.5-shift)*focusScale()+.5;
}
