// Law of cosines with a rest-pose pole. Project that pole into the
// plane of possible elbows (or knees) and keep both bone lengths.
vec3 jointAt(vec3 root,vec3 joint,vec3 end,vec3 target) {
    vec3 a=joint-root,b=end-joint,d=target-root;
    float inv=1./dot(d,d);
    vec3 centre=d*(.5+.5*(dot(a,a)-dot(b,b))*inv);
    vec3 pole=a-d*(dot(a,d)*inv);
    float h2=max(0.,dot(a,a)-dot(centre,centre));
    return root+centre+pole*sqrt(h2/max(1.e-10,dot(pole,pole)));
}

void bone(vec3 a,vec3 b,vec3 origin,vec3 moved,inout vec3 p,inout vec3 n){
    // Minimal rotation taking a to b. Their equal lengths remove both
    // normalizations. The joint limits exclude a half turn.
    float inv=1./dot(a,a);
    vec3 k=cross(a,b)*inv;
    float f=1./(1.+dot(a,b)*inv);
    vec3 dp=cross(k,p-origin),dn=cross(k,n);
    p+=moved-origin+dp+f*cross(k,dp);
    n+=dn+f*cross(k,dn);
}

void grip(int part,inout vec3 p,inout vec3 n) {
    if(part==9) p+=sign(p.x)*handleMotion(5);
    else cockpitMotion(part-4,p,n);
}

// Integer part selects a limb. Quarter steps select upper, lower,
// and hand/foot bones. Shared vertices interpolate only at joints.
void limb(float bindValue,inout vec3 p,inout vec3 n) {
    int part=int(bindValue);
    float weight=4.*fract(bindValue);
    if(weight>=2.) {
        grip(part,p,n);
        return;
    }
    vec3 root,joint,end;
    if (part==7) {
        root=vec3(.183,-.241,1.311);
        joint=vec3(.21410345,-.13649142,.99953973);
        end=vec3(.041,.076,1.088);
    } else if (part==8) {
        root=vec3(-.183,-.241,1.311);
        joint=vec3(-.23934,-.29340,.99009);
        end=vec3(-.287,-.010,1.009);
    } else {
        float side=sign(p.x);
        root=vec3(side*.091,-.222,.826);
        joint=vec3(side*.14717317,.23284751,.86590381);
        end=vec3(side*.130,.430,.424);
    }
    vec3 target=end,dummy=vec3(0.);
    grip(part,target,dummy);
    vec3 mid=jointAt(root,joint,end,target);
    vec3 a=p,na=n;
    if(weight<1.) bone(joint-root,mid-root,root,root,a,na);
    if(weight>1.) grip(part,a,na);
    if(weight>0.) bone(end-joint,target-mid,joint,mid,p,n);
    p=mix(p,a,abs(weight-1.));
    n=mix(n,na,abs(weight-1.));
}

// Rotate around the upper cervical joint, toward the turn. World height
// of the right axis stays continuous through the vertical and inverted.
void pilotMotion(float bindValue,inout vec3 p,inout vec3 n){
    int part=int(bindValue);
    if (part==6) {
        vec3 pivot=vec3(0.,-.25,1.425);
        float gaze=.27*craft.controls.y-.20*craft.right.z+.24*craft.engine.y;
        float tilt=.033*craft.controls.y+.12*craft.right.z;
        mat2 turn=mat2(cos(gaze),-sin(gaze),sin(gaze),cos(gaze));
        mat2 level=mat2(cos(tilt),-sin(tilt),sin(tilt),cos(tilt));
        float attached=1.-4.*fract(bindValue);
        vec3 rest=p,original=n;
        p-=pivot;
        p.xy=turn*p.xy;
        n.xy=turn*n.xy;
        p.xz=level*p.xz;
        n.xz=level*n.xz;
        p=mix(rest,p+pivot,attached);
        n=mix(original,n,attached);
    } else limb(bindValue,p,n);
}
