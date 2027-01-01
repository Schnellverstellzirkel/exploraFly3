#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "traffic.glsl"
#include "airfield_light.glsl"
#include "binder.glsl"
#include "solar.glsl"
#include "solar_receiver.glsl"
layout(location=0) in vec3 local;
layout(location=1) flat in vec3 normal;
layout(location=2) flat in int part;
layout(location=3) flat in int instance;
layout(location=0) out vec4 hdr;

// Coverage of a narrow crease in metres across a projected pixel.
float line(float d,float halfWidth,float foot) {
    float h=max(.5*foot,.001);
    return clamp((halfWidth+h-abs(d))/(2.*h),0.,min(1.,halfWidth/h));
}

void main() {
    Pose p=poses[instance];
    vec3 rel=p.origin.xyz+basis(p)*local;
    float dist=length(rel);
    vec3 v=-rel/dist;
    float w=p.right.w,belt=p.axles.w;
    float x=abs(local.x),y=local.y,z=local.z;
    vec2 hub=vec2(abs(y)-p.axles.x,z-p.axles.y);
    float radius=length(hub)/p.axles.y;
    float foot=min(.65,max(.001,length(fwidth(local))));
    vec3 paint=p.paint.rgb;
    vec3 emit=vec3(0.);
    vec3 n=normal;
    float rough=.104,f0=.043,ao=.35+.65*smoothstep(.04,.65,z);
    bool van=p.paint.w>2.5;
    if(part==1||part==2) {
        // Recesses cut through the outer steel reveal an inner liner and tyres.
        if(radius<1.135&&x>w-.24) discard;
        if(part==1||radius<1.20||(van&&z<.87)) {
            paint=vec3(.031,.035,.038);
            rough=.34;
        } else if(abs(n.y)>.68) {
            bool front=y>0.;
            if(x>.56*w&&abs(z-(belt-.225))<.116) {
                paint=front?vec3(.45,.49,.5):vec3(.49,.009,.005);
                float ring=length(vec2(x-.719*w,z-belt+.225));
                float edge=line(ring-.070,.010,foot);
                if(front) {
                    if(x>.867*w)paint=vec3(.62,.24,.016);
                    else paint*=.24+.66*edge;
                    emit=vec3(.91,.97,1.)*(.48+4.*edge);
                } else paint+=vec3(.29,.103,.071)*line(z-belt+.248,.017,foot);
            } else if(x<.54*w&&front&&z<belt-.172) {
                float ribs=cos(148.*z)*(1.-smoothstep(.007,.047,foot));
                paint=vec3(.019+.013*ribs+.12*line(z-belt+.332,.023,foot));
            }
            if(x<.155&&abs(z-(belt-.50))<.074) paint=vec3(.71);
            paint*=1.-.73*line(z-belt+.105,.006,foot);
        } else {
            float post=van?p.cabin.y-1.35:.041;
            float seam=min(abs(y-p.cabin.x),min(abs(y-p.cabin.y+.16),abs(y-post)));
            if(van) seam=min(seam,abs(y+.46));
            paint*=1.-.86*line(seam,.007,foot);
            float grip=min(abs(y-post-.196),abs(y-p.cabin.x-.25));
            float handle=line(grip,.101,foot)*line(z-belt+.178,.029,foot);
            paint=mix(paint,vec3(.052),handle);
            float rub=line(z-belt+.473,.031,foot);
            paint*=1.-.66*rub;
            // Stamped waist crease and the turned wheel-arch lip.
            n.z+=.21*line(z-belt+.139,.027,foot)-.17*line(z-belt+.198,.024,foot);
            n.yz+=.29*vec2(sign(y),1.)*hub*line(radius-1.23,.049,foot/p.axles.y);
        }
        n=normalize(n+vec3(.04*local.x,.014*y,.34*z/belt-.14));
    } else if(part==3) {
        bool side=abs(n.x)>.7;
        float margin=min(z-belt-.044,min(p.up.w-.13,van?2.16:3.)-z);
        if(side) {
            margin=min(margin,min(y-p.cabin.x-.12,p.cabin.y-y-.12));
            margin=min(margin,van?y-p.cabin.y+1.295:abs(y-.041)-.061);
            if(van&&y<p.cabin.y-1.42) {
                float edge=min(min(y-p.cabin.x-.13,p.cabin.y-1.42-y),
                               min(z-belt-.071,min(2.25,p.up.w-.18)-z));
                paint*=1.-.37*line(edge,.013,foot);
                paint*=1.-.68*line(y+.46,.008,foot);
                if(p.cabin.z>.5) margin=min(edge-.031,min(y+.386,2.11-z));
            }
        } else margin=min(margin,w-.228-x);
        if(margin>-.028) {
            paint=margin>0.?vec3(.013,.029,.035):vec3(.012);
            // Through dark glass, light from the opposite window can only
            // reach the eye along a ray passing above the seats.
            vec3 ray=-v*basis(p);
            vec3 far=local+ray*(1.55/max(.12,abs(ray.x)));
            if(side&&margin>0.&&far.y>p.cabin.x&&far.y<p.cabin.y&&
               far.z>belt+.19&&far.z<min(p.up.w-.13,2.16))
                paint+=vec3(.042,.063,.071);
            n=normalize(n+vec3(.068*local.x,.02*y,.07*(z-belt-.24)));
            rough=.073;
        }
    } else if(part==4||part==5||part==6) {
        paint=vec3(.019,.02,.023);
        rough=.39;
        ao*=part==5?.81:.25;
        if(part==5&&radius<.67) {
            float angle=atan(hub.y,sign(y)*hub.x)+p.axles.z;
            float spokes=.5+.5*cos(6.*angle+.58*radius);
            float metal=max(1.-smoothstep(.19,.235,radius),smoothstep(.55,.586,radius));
            float bars=mix(smoothstep(.33,.56,spokes),.52,smoothstep(.018,.12,foot));
            paint+=vec3(.35,.361,.371)*max(metal,bars);
            float lip=line(radius-.58,.043,foot/p.axles.y);
            n=normalize(n+vec3(0.,sign(y)*hub.x,hub.y)*lip*3.);
            if(abs(radius-.15)<.028&&spokes>.83) paint*=.29;
            rough=.225;
        }
    } else if(part==7) {
        paint=vec3(.032);
        f0=.74;
    } else if(van&&normal.y<-.93) {
        float frame=min(abs(x-.743),abs(z-2.51));
        paint*=1.-.76*line(min(x,frame),.011,foot);
        if(x<.70&&x>.053&&z>belt+.19&&z<min(2.25,p.up.w-.17)) paint=vec3(.017,.029,.033);
    }
    n=basis(p)*n;
    vec3 l=sunlight.xyz;
    float ndv=clamp(dot(n,v),.001,1.),ndl=max(dot(n,l),0.);
    float visibility=structureVisibility(observer.xyz+rel,n);
    // Pigment under a dielectric clear coat. Broaden the GGX highlight
    // when the curvature becomes unresolved, conserving lobe energy.
    float a2=rough*rough+.049*foot*foot;
    float fresnel=f0+(1.-f0)*fifthPower(1.-ndv);
    float coat=3.14159265*binderGGX(ndl,ndv,dot(l+v,l+v),a2);
    vec3 r=reflect(-v,n);
    vec3 env=mix(vec3(.108,.105,.093),skyLight(r),smoothstep(-.075,.095,r.z));
    vec3 ambient=vec3(.43,.5,.61)*(.72+.28*n.z);
    vec3 beam=vec3(1.8,1.62,1.39)*visibility;
    vec3 color=emit*(1.-p.cabin.w)+paint*(ambient*ao+beam*ndl)*(1.-fresnel)+env*fresnel*ao+beam*ndl*coat;
    hdr=vec4(aerialPerspective(color,-v,dist),1.);
}
