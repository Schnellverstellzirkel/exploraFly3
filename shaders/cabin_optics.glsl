// Approximate the opening seen along a specular ray in aircraft coordinates.
// The elliptical hood follows hoodPoint(). The raked front light, metal
// aft bow and sloping rail use the same cuts as the mesh in framing.cpp.
// Stop at the opposite pane rather than querying the exterior probe for
// rays which hit the back of the cockpit or pass below its rail.
float cabinOpening(vec3 p,vec3 ray,float rough){
    const vec2 scale=1./vec2(.385,.69);
    vec2 o=(p.xz-vec2(0.,1.09))*scale,d=ray.xz*scale;
    float a=max(1.e-6,dot(d,d)),b=dot(o,d);
    float t=(sqrt(max(0.,b*b+a*(1.-dot(o,o))))-b)/a;
    float rake=ray.z+.665*ray.y;
    if(rake>.0001)t=min(t,(1.95-p.z-.665*p.y)/rake);
    t=clamp(t,.0,2.);
    vec3 q=p+t*ray;
    float rail=q.z-1.222+.050*q.y;
    float clearance=min(rail,q.y+.70);
    float penumbra=.027+t*(.023+.75*rough*rough);
    float open=smoothstep(-penumbra,penumbra,clearance);
    if(open<=0.)return 0.;

    // PilotPose::skull, transformed with the same pose as the mirror
    // and eye passes. Moving the head moves the reflected occlusion.
    const vec3 skull=vec3(0.,-.251,1.494);
    vec3 h=skull+2.*cross(pilotHead.xyz,pilotHead.w*skull+cross(pilotHead.xyz,skull));
    vec3 centre=h+pilotHeadShift.xyz-p;
    float along=clamp(dot(centre,ray),0.,t);
    vec3 offset=centre-along*ray;
    offset.z*=.80;
    float radius=.019+along*(.018+.64*rough*rough);
    return open*smoothstep(.105-radius,.105+radius,length(offset));
}

// Display units match the solar normalization used by the panel lamps.
// Dimming is driven by exterior light, independently of display content.
float chartBacklight(vec3 daylight){
    const float luxScale=133100./dot(vec3(.2126,.7152,.0722),vec3(1.,.982,.965));
    float irradiance=dot(daylight,vec3(.2126,.7152,.0722));
    return clamp(.16*irradiance,2./luxScale,2600./luxScale);
}


// chartMount in cockpit.cpp. This frame is shared by the overmould,
// instrument face and the image of the display in the canopy.
const vec3 chartN=vec3(.3512,-.8273,.4384);
const vec3 chartCentre=vec3(-.218,.355,1.280);
const vec2 chartHalf=vec2(.0432,.0576);
vec2 chartOffset(vec3 delta){
    return vec2(dot(delta.xy,vec2(.9205,.3907)),dot(delta,vec3(-.1713,.4035,.8988)));
}
