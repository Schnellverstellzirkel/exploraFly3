// Intersect the actual propeller plane. A shutter traversing columns
// sees a different blade phase at each ray. Convolving the tapered
// chord analytically with a C1 Epanechnikov shutter + defocus kernel
// gives smooth leading/trailing motion-blur feathering, exact area
// conservation, and a continuously tapered rounded tip with zero loops.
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
    if(r2>.942*.942)return 0.;
    float r=sqrt(r2);
    float phase=rotor.x+dot(scan,rotor.yz);
    vec3 across=right*cos(phase)-up*sin(phase);
    float chord=.117-.065*smoothstep(.42,1.02,r);
    // Elliptical tip rounding removes the hard geometric cutoff at 0.9271 m.
    float tipT=clamp((r-.858)/.078,0.,1.);
    chord*=mix(1.,sqrt(max(0.,1.-tipT*tipT)),smoothstep(.850,.892,r));
    // Rotational exposure sweep plus finite hyperfocal CoC / penumbra blur.
    float halfBlur=.5*rotor.w*r+.0105+.004*smoothstep(.55,.93,r);
    float a=abs(dot(point,across));
    if(a>=.5*chord+halfBlur)return 0.;
    float mask=smoothstep(-halfBlur,halfBlur,.5*chord-a)
              -smoothstep(-halfBlur,halfBlur,-.5*chord-a);
    return mask*(1.-smoothstep(.888,.940,r));
}
