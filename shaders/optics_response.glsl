// Daylight channel overlap estimated from the public GPR reference
// camera. All rows sum to one. See research/optics for the derivation.
vec3 cameraResponse(vec3 x) {
    vec3 sensor=vec3(dot(x,vec3(.67876496,.17227516,.14895988)),
                     dot(x,vec3(.13815997,.69148258,.17035745)),
                     dot(x,vec3(.06171543,.23290160,.70538297)));
    // The secant between the extreme responses commutes with the inverse
    // camera matrix and preserves hue in linear RGB. Its analytic form
    // also works for neutrals where the two responses coincide.
    const float toe=.0335;
    const float bias=.18/.82+toe;
    float low=min(sensor.r,min(sensor.g,sensor.b));
    float high=max(sensor.r,max(sensor.g,sensor.b));
    vec2 ends=max(vec2(low,high),vec2(0));
    vec2 h=ends*(ends+toe);
    vec2 inverse=1./(h+bias);
    float slope=bias*(ends.x+ends.y+toe)*inverse.x*inverse.y;
    if(low<0.) slope*=ends.y/max(1.e-12,high-low);
    // Keep channel ratios through most of the toe. Let the shoulder
    // converge toward white as the camera channels begin to saturate.
    float ratio=(ends.y+toe)*inverse.y;
    slope+=.8*min(0.,ratio-slope);
    vec3 result=h.y*inverse.y+(x-high)*slope;
    // Rescale only when the developed colour crosses a display boundary.
    float foot=min(0.,min(result.r,min(result.g,result.b)));
    float peak=max(1.,max(result.r,max(result.g,result.b)));
    return (result-foot)/(peak-foot);
}
