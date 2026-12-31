#include "shutter_interval.glsl"
#include "sensor_scan.glsl"

// Integral of a periodic pulse of width w, averaged over [x,x+f].
// The signed number of full turns and one partial turn give the
// primitive. The tail covers a footprint wrapping across the seam.
float bladePrefix(float x,float w,float f) {
    const float period=3.14159265359;
    float n=floor(x/period),m=x-n*period;
    float d=clamp(w-m,0.,f);
    float e=max(0.,m+f-period),tail=min(w,e);
    return n*w+min(m,w)+d+(tail*(e-.5*tail)-.5*d*d)/f;
}

// For a long sweep the transverse offset is sinusoidal. Solve for
// the angles at both chord edges and integrate all crossings, including
// the opposite blade. Both time and the pixel footprint are boxes.
float sweptChord(float angle,float r,float offset,float chord,float footprint) {
    vec2 ends=asin(clamp((offset+vec2(-.5,.5)*chord)/r,-1.,1.));
    float w=ends.y-ends.x;
    float pixel=min(3.14159265359,footprint/r);
    float span=max(pixel,abs(rotor.w)),f=max(.00001,min(pixel,abs(rotor.w)));
    float start=angle-ends.x-.5*(span+f);
    return clamp((bladePrefix(start+span,w,f)-bladePrefix(start,w,f))/span,0.,1.);
}

// Two opposed blades. Fold to the nearer half-turn and keep the sign of
// the offset for the swept centreline. The rotor and its moving shadow
// must see the same point in the sensor scan.
float blade(vec3 origin,vec3 ray,vec2 scan,float spread) {
#include "traveler_shaft.inc"
    const vec3 up=cross(right,axis);
    vec3 relative=origin-hub;
    float c=dot(ray,axis);
    if(c<.001)return 0.;
    float depth=-dot(relative,axis)/c;
    vec3 point=relative+ray*depth;
    float r2=dot(point,point);
    if(depth<=0.||r2>=radius*radius)return 0.;
    float r=sqrt(r2);
    vec2 t=2.*scan*vec2(lens.right.w,lens.up.w);
    float phase=rotor.x+dot(sensorPosition(t),rotor.yz);
    vec2 radial=vec2(sin(phase),cos(phase));
    vec2 xy=vec2(dot(point,right),dot(point,up));
    float a=dot(xy,radial.yx*vec2(1.,-1.));
    float hand=dot(xy,radial)<0.?-1.:1.;
    a*=hand;
    float travel=max(.00001,rotor.w*r);
    float footprint=max(.009,spread*depth);
    bool eye=lens.offset.w<0.;
    // Half the maximum projected chord plus the largest centre offset.
    if(!eye&&abs(a)>.11+.5*(travel+footprint))return 0.;
    float offset=r-.72;
    float bend=(centreSlope+centreBend*offset)*offset;
    // A pitched section has axial extent. Project its endpoints along
    // the viewing ray onto the rotor disk before integrating the shutter.
    vec3 tangent=(right*radial.y-up*radial.x)*hand;
    // At a crossing the local section is radial to this ray. Its
    // projected width is independent of the mid-exposure phase.
    if(eye)tangent=(right*xy.y-up*xy.x)/max(.0001,r);
    float slope=clamp(dot(ray,tangent)/c,-1.,1.);
    // Nominal 59 in pitch / (2 pi). Ease into the thick inner section.
    float pitch=bladeLead/max(r,pitchRoot);
    float along=max(0.,(r-bladeBreak)/(radius-bladeBreak));
    float tip=max(0.,(r-tipStart)/(radius-tipStart));
    float chord=(wideChord-taper*along*sqrt(along))*(1.-pitch*slope)*sqrt(max(0.,1.-tip*tip));
    if(eye) {
        float angle=atan(a,abs(dot(xy,radial))+1e-10);
        return sweptChord(angle,max(.0001,r),bend,chord,footprint);
    }
    return shutterInterval(vec2(a-bend)+vec2(-.5,.5)*chord,travel,footprint);
}
