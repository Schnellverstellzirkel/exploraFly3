#include "shutter_interval.glsl"
#include "sensor_scan.glsl"

// Two opposed blades. Fold to the nearer half-turn and keep the sign of
// the offset for the swept centreline. The rotor and its moving shadow
// must see the same point in the sensor scan.
float blade(vec3 origin,vec3 ray,vec2 scan,float spread) {
    const vec3 hub=vec3(.1396460,2.2504635,-.6260014);
    const vec3 axis=vec3(-.0846300,.9964068,.0033452);
    const vec3 right=vec3(.9964124,.0846305,0.);
    const vec3 up=cross(right,axis);
    vec3 relative=origin-hub;
    float c=dot(ray,axis);
    if(c<.001)return 0.;
    float depth=-dot(relative,axis)/c;
    vec3 point=relative+ray*depth;
    const float radius=.9271;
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
    // Half the maximum projected chord plus the largest centre offset.
    if(abs(a)>.11+.5*(travel+footprint))return 0.;
    float offset=r-.72;
    a-=(-.0017333+.0182571*offset)*offset;
    // A pitched section has axial extent. Project its endpoints along
    // the viewing ray onto the rotor disk before integrating the shutter.
    vec3 tangent=(right*radial.y-up*radial.x)*hand;
    float slope=clamp(dot(ray,tangent)/c,-1.,1.);
    // Nominal 59 in pitch / (2 pi). Ease into the thick inner section.
    float pitch=.2385/max(r,.40);
    float along=max(0.,(r-.463)/.4641);
    float tip=max(0.,(r-.908)/.0191);
    float chord=(.1235-.053*along*sqrt(along))*(1.-pitch*slope)*sqrt(max(0.,1.-tip*tip));
    return shutterInterval(vec2(a)+vec2(-.5,.5)*chord,travel,footprint);
}
