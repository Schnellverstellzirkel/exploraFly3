vec3 rotatePilot(vec4 q, vec3 v) {
    return v+2.*cross(q.xyz,q.w*v+cross(q.xyz,v));
}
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
    // Solve in the translated shoulder frame. The hands stay
    // attached to the controls as the clavicle moves.
    vec3 travel=part==9 ? vec3(0.) : rotatePilot(pilotChest,root)+pilotTrunkShift.xyz-root;
    vec3 mid=jointAt(root,joint,end,target-travel)+travel;
    vec3 a=p,na=n;
    if(weight<1.) bone(joint-root,mid-(root+travel),root,root+travel,a,na);
    if(weight>1.) grip(part,a,na);
    if(weight>0.) bone(end-joint,target-mid,joint,mid,p,n);
    p=mix(p,a,abs(weight-1.));
    n=mix(n,na,abs(weight-1.));
}

// The glass, the mirror and the caster all consume the same two
// transforms. At the waist the suit tapers to the fixed pelvis.
void pilotMotion(float bindValue,inout vec3 p,inout vec3 n){
    if(bindValue>=7.) {
        limb(bindValue,p,n);
    } else if(bindValue>=6.5) {
        float w=smoothstep(.988,1.30,p.z);
        p=mix(p,rotatePilot(pilotChest,p)+pilotTrunkShift.xyz,w);
        n=mix(n,rotatePilot(pilotChest,n),w);
    } else if(bindValue>6.) {
        // A swept surface between the moving collar and the base of
        // the skull. Parallel transport keeps a circular throat open
        // even at the full shoulder check.
        const vec3 base=vec3(0.,-.251,1.366);
        const vec3 top=vec3(0.,-.251,1.494);
        vec3 root=rotatePilot(pilotChest,base)+pilotTrunkShift.xyz;
        vec3 tip=rotatePilot(pilotHead,top)+pilotHeadShift.xyz;
        vec3 axis=tip-root;
        float L=length(axis);
        vec3 k=vec3(-axis.y,axis.x,0.)/L;
        float r=1./(1.+axis.z/L);
        vec3 a=p-base;
        a.z*=L/.128;
        n.z*=.128/L;
        vec3 da=cross(k,a),dn=cross(k,n);
        p=root+a+da+r*cross(k,da);
        n=normalize(n+dn+r*cross(k,dn));
    } else {
        p=rotatePilot(pilotHead,p)+pilotHeadShift.xyz;
        n=rotatePilot(pilotHead,n);
    }
}
