// Intersect the actual propeller plane. A shutter traversing columns
// sees a different blade phase at each ray. Integrating chord coverage
// in the rotating basis avoids a sampled time loop and its aliasing.
float blade(vec3 origin,vec3 ray,vec2 scan){
    const vec3 hub=vec3(.13286,2.25,-.63571);
    const vec3 axis=vec3(-.09731,.99525,.00316);
    const vec3 right=vec3(.99525,.09731,0.);
    const vec3 up=cross(right,axis);
    vec3 relative=origin-hub;
    float c=dot(ray,axis);
    if(c<.001)return 0.;
    vec3 point=relative-ray*(dot(relative,axis)/c);
    float r2=dot(point,point);
    if(r2>.9271*.9271)return 0.;
    float r=sqrt(r2);
    float phase=rotor.x+dot(scan,rotor.yz);
    vec3 across=right*cos(phase)-up*sin(phase);
    float chord=.117-.065*smoothstep(.42,1.02,r);
    float width=rotor.w*r+.004;
    float distance=dot(point,across);
    float mask=clamp((.5*(chord+width)-abs(distance))/width,0.,min(1.,chord/width));
    return mask*(1.-smoothstep(.867,.9271,r)*.6);
}
