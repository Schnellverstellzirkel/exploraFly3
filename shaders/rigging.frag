#version 460
#extension GL_GOOGLE_include_directive : require
#include "metal.glsl"
layout(location=5) in float skyShift;
layout(depth_less) out float gl_FragDepth;

// CDF and first moment of the projection of a uniform square pixel onto
// a line normal. The density is flat across the middle with linear ramps.
vec2 massAt(float edge,float a,float b) {
    float x=abs(edge),k=.5*(a-b);
    float r=clamp(k+b-x,0.,b);
    float tri=r*r*(.5/b);
    float m=(max(0.,k-x)+tri)/a;
    float moment=.5*max(0.,k*k-x*x)+(k+b-(2./3.)*r)*tri;
    return vec2(edge>=0.?1.-m:m,-moment/a);
}
void main() {
    if(!gl_FrontFacing)discard;
    // Geometry is rasterised with the frame jitter, while the tap integral
    // is over the actual pixel. Undo the lens shift before projecting the line.
    vec3 correction=lens.right.xyz*(lens.offset.x*lens.right.w)-lens.up.xyz*(lens.offset.y*lens.up.w);
    vec3 v=normalize(-relative+dot(relative,lens.forward.xyz)*correction);
    vec3 t=bodyAxes()*vec3(0.,details.x,sqrt(max(0.,1.-details.x*details.x)));
    vec3 q=normal*1.7320508;
    float halfLen=details.y;
    // Offset from the box centre to the eye. Match the 50 mm guard
    // in riggingGlass. Distance is measured in a basis on the view plane.
    vec3 origin=.050*q+halfLen*dot(q,t)*t-relative;
    vec3 side=cross(v,t);
    float sine=length(side);
    side=sine>1e-5?side/sine:bodyAxes()[0];
    vec3 axis=cross(side,v);
    float p=dot(origin,axis);
    float l=halfLen*sine;
    float k=clamp(.5+.5*p/max(l,1e-5),0.,1.);
    // Round away interpolation noise before decoding the two 0.1 mm radii.
    float pair=round(details.w);
    float base=.0001*floor(pair/256.),tip=.0001*mod(pair,256.);
    float radius=sine<1.e-5?max(base,tip):mix(base,tip,k);
    float x=dot(origin,side);
    float y=p-clamp(p,-l,l);
    float distance=length(vec2(x,y));
    vec2 g=abs(vec2(dFdx(x),dFdy(x)));
    float a=max(1.e-7,max(g.x,g.y));
    float b=max(.002*a,min(g.x,g.y));
    vec2 area=massAt(radius-distance,a,b)-massAt(-radius-distance,a,b);
    if(area.x<=.00001)discard;
    // Shade the covered centroid. A sample at the pixel centre could
    // miss the wire altogether. Limit glint energy using normal variance.
    float chord=clamp((distance+area.y/area.x)/radius,0.,1.);
    float facing=sqrt(max(0.,1.-chord*chord));
    vec3 radial=(side*x+axis*y)*(chord/max(1e-7,distance));
    vec3 n=y==0.&&sine>1e-5?normalize(radial+cross(t,side)*facing+t*((base-tip)/(.00001+2.*halfLen))):
                   normalize(radial+v*facing);
    // Only the reconstructed hit participates in depth testing. The
    // conservative front-face bound permits early rejection in reversed Z.
    vec3 closest=(k-.5)*(2.*halfLen)*t-origin;
    vec3 hit=closest+radius*n;
    float z=dot(hit,lens.forward.xyz);
    gl_FragDepth=min(gl_FragCoord.z,lens.forward.w/max(.001,z));
    float rough=sqrt(sqrt(.016+min(.21,dot(g,g)/(12.*radius*radius))));
    float h=grid.eye.z+hit.z;
    float clearSky;
    vec3 horizontal=cloudAmbient(hit.xy,h,clearSky);
    vec3 sky=vec3(.057,.062,.047)*max(.0,sun.z)/pi*(.5-.5*n.z)+incidentSky(n,horizontal,clearSky);
    float mask=cloudLight(hit.xy,h)*airLight(occlusion,gridPoint(grid,hit.xy),h)*aircraftSunPoint(aircraftMap,hit,n);
    vec3 beam=direct.rgb*max(0.,dot(n,sun.xyz))*mask;
    vec3 reflected=environment(reflect(-v,n),rough);
    vec3 light=.96*vec3(.007,.009,.011)*(sky+beam/pi)+beam*specular(n,v,vec3(.042),rough)
            +reflected*mix(.042,1.-rough,pow5(1.-max(0.,dot(n,v))));
    color=vec4(light,min(1.,area.x));
}
