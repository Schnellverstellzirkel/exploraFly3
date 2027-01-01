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
float blade(vec3 origin,vec3 ray,vec2 scan,float spread,out vec3 point) {
#include "traveler_shaft.inc"
    const vec3 up=cross(right,axis);
    point=vec3(0.);
    vec3 relative=origin-hub;
    float c=dot(ray,axis);
    if(c<.001)return 0.;
    float depth=-dot(relative,axis)/c;
    point=relative+ray*depth;
    float r2=dot(point,point);
    if(depth<=0.||r2>=radius*radius)return 0.;
    float r=sqrt(r2);
    vec2 t=2.*scan*vec2(lens.right.w,lens.up.w);
    float phase=rotor.x+dot(equisolidPosition(t),rotor.yz);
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
    // Match the measured twist of the 59 inch section series.
    float pitch=bladeLead/(max(r,pitchRoot)+pitchShift);
    float along=max(0.,(r-bladeBreak)/(radius-bladeBreak));
    float tip=max(0.,(r-tipStart)/(radius-tipStart));
    float chord=(wideChord-taper*along*along)*(1.-pitch*slope)*sqrt(max(0.,1.-tip*tip));
    if(eye) {
        float angle=atan(a,abs(dot(xy,radial))+1e-10);
        return sweptChord(angle,max(.0001,r),bend,chord,footprint);
    }
    return shutterInterval(vec2(a-bend)+vec2(-.5,.5)*chord,travel,footprint);
}

float blade(vec3 origin,vec3 ray,vec2 scan,float spread) {
    vec3 point;
    return blade(origin,ray,scan,spread,point);
}

// Two diffuse hemispheres light the matte back of the pitched blade.
// The white nose bowl replaces some of that light. Approximate the
// illuminated area by an equal disk facing the rotor. Tilt is about
// the radius, so the tangential terms cancel across the disk.
vec3 bladeFace(vec3 point) {
#include "traveler_shaft.inc"
    const float h=.26, size=.32;
    float r2=dot(point,point),r=sqrt(r2);
    float pitch=bladeLead/(max(r,pitchRoot)+pitchShift);
    float cosine=inversesqrt(1.+pitch*pitch);
    vec3 n=cosine*(cross(axis,point)*(pitch/max(.001,r))-axis);
    float elevation=(cabinAxes()*n).z;
    vec3 lamp=sunlight.xyz*cabinAxes();
    float sun=dot(lamp,axis);
    float a=r2+h*h-size*size;
    float fill=.5*cosine*(1.-a*inversesqrt(a*a+4.*h*h*size*size));
    vec3 sky=vec3(.007,.015,.041)+elevation*vec3(.005,.012,.033);
    vec3 bowl=vec3(.028,.043,.066)+max(0.,sun)*vec3(.092,.096,.106);
    vec3 back=mix(sky,bowl,fill);
    // When the aircraft turns away from the light, the same bowl
    // intercepts rear illumination over part of the swept disk.
    float direct=dot(n,lamp);
    if(direct>0.){
        float depth=max(.0001,-sun);
        vec3 hit=point*depth+h*(lamp-axis*sun);
        float open=smoothstep((size-.035)*depth,(size+.035)*depth,length(hit));
        back+=vec3(.080,.077,.073)*direct*open;
    }
    return back;
}
