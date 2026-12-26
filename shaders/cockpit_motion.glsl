// Grips and pilot use the same offsets in body metres. The pivoting levers
// keep a fixed length even at simultaneous full roll and pitch command.
vec3 handleMotion(int part) {
    if (part==5) return vec3(0.,.053*clamp(craft.controls.z,-1.,1.),0.);
    float lever=part==3?.6:.14;
    vec2 shift=part==3 ? vec2(.072,-.068)*clamp(craft.controls.yx,-1.,1.)
                       : vec2(0.,.077*clamp(2.*abs(craft.origin.w)-3.,-1.,1.));
    return vec3(shift,sqrt(lever*lever-dot(shift,shift))-lever);
}

void cockpitMotion(int part,inout vec3 p,inout vec3 n) {
    vec3 travel=handleMotion(part);
    if (part==5) {
        p+=sign(p.x)*travel;
        return;
    }
    vec3 pivot=part==3 ? vec3(0.,.145,.497) : vec3(-.292,.056,.862);
    vec3 tilt=travel/(part==3?.6:.14);
    // Rodrigues rotation carrying +Z to +Z+tilt.
    vec3 k=vec3(-tilt.y,tilt.x,0.);
    float f=1./(2.+tilt.z);
    vec3 dp=cross(k,p-pivot),dn=cross(k,n);
    p+=dp+f*cross(k,dp);
    n+=dn+f*cross(k,dn);
}
