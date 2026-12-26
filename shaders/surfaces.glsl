// Keep all components of a hinge rigid, including its recessed nose,
// closing ribs and any mechanism attached to that component.
struct Hinge {float start,end,y,z,sweep,rise;};
#define HINGE(name,start,end,y,z,sweep,rise) const Hinge name=Hinge(start,end,y,z,sweep,rise);
#define HINGE_LIMIT(name,value) const float name=value;
#include "../engine/hinges.inc"
#undef HINGE_LIMIT
#undef HINGE

vec3 rotateAbout(vec3 v,vec3 axis,float c,float s){
    return c*v+s*cross(axis,v)+(1.-c)*dot(axis,v)*axis;
}
void surfaceMotion(int part,inout vec3 p,inout vec3 n,inout vec3 transfer){
    float side=(part==10||part==12||part==15||part==17)?-1.:1.;
    Hinge h;
    float angle;
    if(part<=11){
        h=aileron;
        float roll=side*craft.controls.y;
        angle=-roll*(roll>0.?23.:16.);
    }else if(part<=13){
        h=elevator;
        float pitch=craft.controls.x;
        angle=-pitch*(pitch>0.?24.:19.);
    }else if(part==14){
        h=rudder;
        angle=28.*craft.controls.z;
    }else if(part<=16){
        h=brakeUpper;
        angle=brakeUpperDegrees*craft.controls.w;
    }else{
        h=brakeLower;
        angle=brakeLowerDegrees*craft.controls.w;
    }
    vec3 pivot=part==14?vec3(0.,h.y,h.start):vec3(side*h.start,h.y,h.z);
    vec3 axis=part==14?vec3(0.,h.sweep,1.):vec3(1.,side*h.sweep,side*h.rise);
    axis=normalize(axis);
    float c=cos(radians(angle)),s=sin(radians(angle));
    p=pivot+rotateAbout(p-pivot,axis,c,s);
    n=rotateAbout(n,axis,c,s);
    if(part<15)transfer=rotateAbout(transfer,axis,c,s);
}
void surfaceMotion(int part,inout vec3 p,inout vec3 n){
    vec3 unused=vec3(0.);
    surfaceMotion(part,p,n,unused);
}
