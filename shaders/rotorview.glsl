// Meridional blade sections, generated from the same indexed triangles as
// the stationary propeller. A local +Z blade rotates towards +X when hand=1.
layout(binding=1) uniform sampler2D sections;
const float period=1.57079632679;
#define propEdge craft.controls.x
#define maxTangent craft.controls.y
#define halfDepth craft.controls.z
float hubY(float hand) {return hand>0.?craft.instruments.x:craft.instruments.y;}
float phaseAt(float hand) {return hand>0.?craft.rotors.x:craft.rotors.y;}
float wrapBlade(float a) {return a-period*round(a/period);}
float shutterAngle() {return abs(craft.rotors.z)*.10471975512*lens.offset.z;}

float columnAt(float r) {
    float w=float(textureSize(sections,0).x);
    return (.5+(w-1.)*.5*r)/w;
}
vec4 spanAt(float r) {
    return textureLod(sections,vec2(columnAt(r),.5/float(textureSize(sections,0).y)),0.);
}
float levels(){
    return float((textureSize(sections,0).y-1)/3);
}
vec2 foilUv(float r,float y,vec2 limits) {
    float height=float(textureSize(sections,0).y);
    float f=clamp((y-limits.x)/max(.00001,limits.y-limits.x),0.,1.);
    return vec2(columnAt(r),(1.5+f*(levels()-1.))/height);
}
vec4 foilAt(float r,float y,vec2 limits) {
    return textureLod(sections,foilUv(r,y,limits),0.);
}

vec4 supports(float r,float b){
    float y=(1.5+levels()+(.25*levels()-.25)*(clamp(b,-2.,2.)+2.))/float(textureSize(sections,0).y);
    return textureLod(sections,vec2(columnAt(r),y),0.);
}

struct Trace {
    vec2 angle;
    vec2 depth;
};
const Trace emptyTrace=Trace(vec2(1.,-1.),vec2(0.));

// Intersect the ray with the swept radial/axial silhouette. Only the shape
// changes with radius, not with shaft phase. The ray can be edge-on.
vec2 margins(vec3 p) {
    vec2 ys=spanAt(length(p.xz)).xy;
    return vec2(p.y-ys.x,ys.y-p.y);
}
vec2 clipBlade(vec3 p,vec3 d,vec2 bounds) {
    int samples=abs(d.y)<.23?17:7;
    vec2 m=margins(p+d*bounds.x);
    vec2 hit=vec2(2.,-1.);
    for(int i=1;i<=samples;i++){
        float f=float(i)/float(samples);
        vec2 n=margins(p+d*mix(bounds.x,bounds.y,f));
        if(all(greaterThanEqual(max(m,n),vec2(0.)))){
            vec2 cut=abs(m)/max(abs(n-m),vec2(.0000001));
            vec2 a=mix(vec2(0.),cut,lessThan(m,vec2(0.)));
            vec2 b=mix(vec2(1.),cut,lessThan(n,vec2(0.)));
            vec2 u=(float(i-1)+vec2(max(a.x,a.y),min(b.x,b.y)))/float(samples);
            if(u.y>=u.x) hit=vec2(min(hit.x,u.x),max(hit.y,u.y));
        }
        m=n;
    }
    return mix(bounds.xx,bounds.yy,hit);
}

Trace traceSide(vec3 p,vec3 d,float hand,float travel,float first) {
    float dy=abs(d.y)>.000001?d.y:.000001;
    vec2 ty=(vec2(-halfDepth,halfDepth)-p.y)/dy;
    if(abs(d.y)<.000001&&abs(p.y)>halfDepth)return emptyTrace;
    float A=max(1.e-10,dot(d.xz,d.xz)),B=dot(p.xz,d.xz);
    float C=dot(p.xz,p.xz);
    float det=B*B-A*(C-propEdge*propEdge);
    if(det<=0.)return emptyTrace;
    vec2 tr=(vec2(-1.,1.)*sqrt(det)-B)/A;
    vec2 bounds=vec2(max(first,max(tr.x,min(ty.x,ty.y))),min(tr.y,max(ty.x,ty.y)));
    if(bounds.y<=bounds.x)return emptyTrace;
    // The solid spinner blocks the opposite face of a grazing chord.
    vec4 cones=texelFetch(sections,ivec2(0,1),0);
    vec2 cone=hand>0.?cones.xy:cones.zw;
    vec3 start=p+d*bounds.x;
    float shaft=cone.x+cone.y*start.y;
    float change=cone.y*d.y;
    float rr=dot(start.xz,start.xz)-shaft*shaft;
    if(rr<0.)return emptyTrace;
    float dr=dot(start.xz,d.xz)-shaft*change;
    float inside=dr*dr-(A-change*change)*rr;
    if(inside>0.){
        float den=sqrt(inside)-dr;
        if(den>0.)bounds.y=min(bounds.y,bounds.x+rr/den);
    }

    vec2 mid=p.xz+d.xz*(.5*(bounds.x+bounds.y));
    float azimuth=atan(mid.x,mid.y+1.e-10);
    float centre=wrapBlade(hand*(azimuth-phaseAt(hand)));
    float r=length(mid);
    float transverse=.5*(bounds.y-bounds.x)*sqrt(A);
    if(r>transverse+maxTangent&&abs(centre)>.5*travel+
       asin(clamp((transverse+maxTangent)/max(.001,r),0.,1.)))return emptyTrace;

    bounds=clipBlade(p,d,bounds);
    if(bounds.y<=bounds.x)return emptyTrace;
    Trace h=emptyTrace;
    h.angle=vec2(10.,-10.);
    const int count=9;
    for(int j=0;j<count;j++){
        float f=float(j)/float(count-1);
        // Higher density near the two sharp profile extrema.
        f=f*f*(3.-2.*f);
        float t=mix(bounds.x,bounds.y,f);
        vec3 q=p+d*t;
        float rho=length(q.xz);
        vec4 span=spanAt(rho);
        vec2 angle=foilAt(rho,q.y,span.xy).xy;
        float delta=atan(q.x*mid.y-q.z*mid.x,dot(q.xz,mid)+1.e-10);
        vec2 a=centre+hand*delta-angle.yx;
        if(a.x<h.angle.x){h.angle.x=a.x;h.depth.x=t;}
        if(a.y>h.angle.y){h.angle.y=a.y;h.depth.y=t;}
    }
    float shift=period*round((h.angle.x+h.angle.y)*(.5/period));
    h.angle-=shift;
    return h;
}

// A ray through the shaft-normal plane at radius r has transverse
// slope b and radial slope a. The projected angular support function gives
// both bounds and their axial offsets. Correct each for its own parallax.
Trace sweepBlade(vec3 p,vec3 d,float hand,float travel,float first) {
    vec2 v=d.xz/(abs(d.y)>.00001?d.y:.00001);
    vec2 q=p.xz-v*p.y;
    float r=length(q);
    float a=dot(v,q)/max(.001,r);
    if(abs(d.y)<.46 || r<.535+abs(a)*.13 || (r>1.92&&abs(a)>.28))
        return traceSide(p,d,hand,travel,first);
    if(r>propEdge+.001||(halfDepth*sign(d.y)-p.y)/d.y<first)return emptyTrace;
    float b=hand*dot(v,vec2(q.y,-q.x))/r;
    float centre=wrapBlade(hand*(atan(q.x,q.y+1.e-10)-phaseAt(hand)));
    if(abs(centre)>.5*travel+(maxTangent+abs(b)*halfDepth)/(r-halfDepth*abs(a)))return emptyTrace;
    vec2 y=supports(r,b).zw;
    vec2 x=r+a*y,z=b*y;
    vec2 rs=sqrt(x*x+z*z);
    vec2 bs=b*r/rs;
    vec4 lo=supports(rs.x,bs.x);
    vec4 hi=supports(rs.y,bs.y);
    y=vec2(lo.z,hi.w);
    vec2 g=vec2(lo.x,hi.y)+bs*y/rs;
    vec2 angle=centre+atan(b*y,r+a*y)-g;
    return Trace(angle.yx,(y.yx-p.y)/d.y);
}

// Antiderivative of a periodic box. It also integrates complete revolutions.
float through(float x,float width) {
    float n=floor(x/period);
    return n*width+min(width,x-period*n);
}
float coverage(vec2 interval,float travel) {
    float width=clamp(interval.y-interval.x,0.,period);
    return clamp((through(.5*travel-interval.x,width)-
                  through(-.5*travel-interval.x,width))/travel,0.,1.);
}
// A pixel and a shutter both filter the blade edges. Their convolution
// is a trapezoid. For intervals spanning the wrap, the time integral alone
// suffices as the broad shutter already covers most of the period.
float exposed(vec2 band,float travel,float footprint) {
    float width=band.y-band.x;
    if(width<=0.)return 0.;
    if(width+travel+footprint>period)return coverage(band,travel);
    float h=.5*(travel+footprint);
    float narrow=min(travel,footprint);
    vec2 x=max(h-abs(band),vec2(0.));
    vec2 d=min(x,vec2(narrow));
    vec2 c=d*(x-.5*d)/(travel*footprint);
    c=mix(c,1.-c,greaterThan(band,vec2(0.)));
    return clamp(c.y-c.x,0.,1.);
}

// The far layer is visible precisely when it covers a ray while the near
// layer does not. Independent alpha blending fails when the blades cross.
float overlap(vec2 farBand,vec2 nearBand,float travel) {
    float w=clamp(nearBand.y-nearBand.x,0.,period);
    float start=farBand.x+mod(nearBand.x-farBand.x,period);
    float stop=min(farBand.y,farBand.x+period);
    return coverage(vec2(start,min(stop,start+w)),travel)+
           coverage(vec2(farBand.x,min(stop,start+w-period)),travel);
}

vec2 meanHit(Trace h,float travel) {
    float width=max(.00001,h.angle.y-h.angle.x);
    vec2 x=vec2(-.5,.5)*travel-h.angle.x;
    vec2 n=floor(x/period),m=clamp(x-n*period,vec2(0.),vec2(width));
    float turns=n.y-n.x;
    float dist=turns*width+(m.y-m.x);
    float f=.5*(turns*width*width+(m.y-m.x)*(m.y+m.x))/max(.0000001,width*dist);
    if(dist<=.00001) f=h.angle.x<0.?1.:0.;
    return mix(vec2(h.depth.x,h.angle.x),vec2(h.depth.y,h.angle.y),clamp(f,0.,1.));
}
