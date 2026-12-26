// Beckmann masking for a projected slope distribution. The horizontal
// components of the direction are expressed in the wind basis.
float smithWater(float cosine,vec2 direction,vec2 alpha2) {
    float a=cosine*inversesqrt(max(dot(alpha2,direction*direction),1.e-12));
    return a>=1.6?1.:((3.535+2.181*a)*a)/(1.+a*(2.276+2.577*a));
}

// The reflected ray moves by 2 d((v.n)n). Project its differential onto
// the radial and tangential axes of the solar limb.
float reflectedVariance(vec3 axis,vec3 r,vec3 n,float nv,mat2 wind,vec2 alpha2) {
    vec2 g=(nv*axis.xy-dot(n,axis)*r.xy)*wind;
    return (2.*n.z*n.z)*dot(g*g,alpha2);
}

// Fourth and sixth moments distinguish a luminous disc from a Gaussian
// with the same covariance. Expand 2 J1(2 sqrt(t))/2 sqrt(t) after
// factoring out exp(-t/2). Use the trace and determinant of C^-1 S.
float discCorrection(float value,float trace,float det,float x) {
    float k1=x-trace;
    float k2=2.*trace*(trace-2.*x)+4.*det*(2.*value-1.);
    float k3=24.*(trace*trace-det)*x-8.*trace*trace*trace-24.*trace*det*(2.*value-1.);
    float fourth=k1*k1+k2;
    float sixth=k1*(fourth+2.*k2)+k3;
    // Continue the cubic at its inflection by its tangent. Otherwise
    // the outer tail can turn upward and produce a second bright rim.
    float b=clamp(trace-2.*det*value/max(x,1.e-10),0.,trace);
    float tail=max(0.,k1-4.*b);
    sixth-=tail*tail*tail;
    return max(0.,1.+(sixth-6.*fourth)/144.);
}

float sunReflection(vec3 n,vec3 view,float nv,Ripples ripple,vec3 reflected,float halfPixel) {
    const float radius=.00465;
    const float r2=radius*radius;
    float nl=dot(n,sun.xyz);
    vec3 sum=view+sun.xyz;
    if(nl<=0.||nv<=0.||sum.z<=.00001)return 0.;
    vec2 residual=sum.xy+sum.z*ripple.slope;
    float extent=radius+sqrt(2.)*halfPixel;
    float reach=sum.z+extent;
    // Conservative support of the solar disc, pixel and all but 1e-8
    // of the Gaussian slope probability. Most of a lake misses the sun.
    float along=clamp(ripple.alongShare,.5,.93);
    float limit=(74.*along)*ripple.unresolved*reach*reach+2.*extent*extent*(1.+dot(ripple.slope,ripple.slope));
    if(dot(residual,residual)>limit)return 0.;
    vec2 d=dot(breeze.xy,breeze.xy)>0.?normalize(breeze.xy):vec2(1.,0.);
    mat2 wind=mat2(d,vec2(-d.y,d.x));
    // Scale- and slick-aware anisotropic slope covariance from the active
    // unresolved bands of the Donelan-Banner + Horvath directional spectrum.
    vec2 alpha2=ripple.unresolved*vec2(2.*along,2.*(1.-along));
    float pixel=halfPixel*halfPixel/3.;
    float weight=smoothstep(0.,.1*r2,ripple.unresolved+pixel);
    float disc=0.;
    if(weight<1.) {
        vec3 delta=reflected-sun.xyz;
        vec3 radial=delta-reflected*dot(reflected,delta);
        radial*=inversesqrt(max(dot(radial,radial),1.e-20));
        float u=pixel+reflectedVariance(radial,reflected,n,nv,wind,alpha2);
        float v=pixel+reflectedVariance(cross(reflected,radial),reflected,n,nv,wind,alpha2);
        // The circular limb recedes quadratically in the tangent direction.
        float width=sqrt(max(1.e-18,5.*u+(2.5/r2)*v*v));
        float edge=radius-length(delta)-.5*v/radius;
        disc=smoothstep(-width,width,edge)*fresnelWater(nv)/(pi*r2);
    }

    // Transform not only the slopes but also the source profile. The
    // differential of (v+l).xy/(v+l).z applied to a uniform disc gives S.
    vec2 p=(sum.xy*wind)/sum.z;
    vec2 q=(residual*wind)/sum.z;
    vec2 l=sun.xy*wind;
    vec2 t=l-sun.z*p;
    float source=.5*r2+2.*pixel;
    float scale=source/(sum.z*sum.z);
    vec2 k=sun.z+l*p;
    vec2 diagonal=scale*(k*k+l.yx*l.yx*(1.+p*p));
    float off=scale*(p.x*p.y-t.x*t.y);
    vec2 a=diagonal+alpha2;
    // det(I + p p' - t t') = (l.z + dot(l.xy,p))^2. The direct
    // subtraction is ill-conditioned with the sun almost at the horizon.
    float root=.5*scale*dot(sum,sum)/sum.z;
    float detS=root*root;
    float mixed=dot(alpha2.yx,diagonal);
    float det=max(1.e-22,detS+mixed+alpha2.x*alpha2.y);
    vec2 z=(a.yx*q-off*q.yx)/det;
    float value=max(0.,dot(z,q));
    if(value>20.)return (1.-weight)*disc;
    float shape=exp(-value);
    if(scale>.012*ripple.unresolved) {
        float fraction=.5*r2/source;
        float tr=fraction*(2.*detS+mixed)/det;
        float minor=fraction*fraction*detS/det;
        float x=2.*fraction*max(0.,value-dot(z*z,alpha2));
        shape*=discCorrection(value,tr,minor,x);
    }
    float m2=1.+dot(p,p);
    float distribution=shape*n.z*m2*m2*inversesqrt(det)/pi;
    float fresnel=fresnelWater(.5*length(sum));
    float masking=smithWater(nl,sun.xy*wind*n.z,alpha2)*
                  smithWater(nv,view.xy*wind*n.z,alpha2);
    return mix(disc,distribution*masking*fresnel/(4.*nv),weight);
}
