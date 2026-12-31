// Lookup coordinate shared by the sky builder and every observer.
// x measures horizontal separation from the sun, folded by mirror symmetry.
// Includes the solar image functions below. Callers include view.glsl first.
const float pi=3.14159265359;
const vec3 solarColor=vec3(1.,.982,.965);

// Allocate independent endpoint texels at the planet tangent. Ground is
// indexed by the distance to the first intersection relative to the tangent
// distance. This naturally increases resolution near a low-altitude horizon.
int skySeam(int rows) { return rows/3; }

#ifdef FLY_SCENE
#include "cloudweather.glsl"

// Integrate the coastal exponential along the local parabolic Earth.
// For an ascending half-chord, approximate the scaled erfc with its
// horizontal value and slope, and the 1/x and 1/x³ asymptotes.
float marineHalf(float h,float mu){
    float x=mu*sqrt(radius/(2.*marineHeight));
    const float a=2./sqrt(pi);
    const float b=8./pi-2.;
    float erfcx=(1.+x*(a+x*b))/(1.+x*(2.*a+x*(2.+x*(b*sqrt(pi)))));
    return sqrt(.5*pi*marineHeight*radius)*exp(-h/marineHeight)*erfcx;
}

float marineColumn(float h,float mu,float limbSin){
    float ascending=marineHalf(h,abs(mu));
    if(mu>=0.)return ascending;
    if(mu<-limbSin){
        float seaCos=sqrt(max(0.,(mu*mu-limbSin*limbSin)/(1.-limbSin*limbSin)));
        return max(0.,marineHalf(0.,seaCos)-ascending);
    }
    float tangent=max(0.,h-(radius+h)*mu*mu/(1.+sqrt(max(0.,1.-mu*mu))));
    return max(0.,2.*marineHalf(tangent,0.)-ascending);
}

// One 9.5 km ice layer. The advected position is the same in main,
// reflected and surround views. Integrating a finite-depth fall streak
// suppresses transverse frequencies that cross many cells at grazing
// incidence. All A matrices have rows in cycles per 32.768 km tile.
float iceColumn(vec3 ray,float h,out float slant){
    slant=1.;
    if(ray.z<=.015||h>=9.5||weather.w<=0.)return 0.;
    // The molecular lookup in the mirror starts at the receiver. Its
    // ice intersection, like cloudBand, starts at the reflected eye.
#if defined(MIRRORED) && !defined(PANORAMA)
    float start=.001*(2.*options.z-grid.eye.z);
#else
    float start=h;
#endif
    float dz=9.5-start;
    float x=(radius+start)*ray.z;
    float c=dz*(2.*radius+9.5+start);
    float root=sqrt(x*x+c);
    float d=c/(x+root);
    slant=d/dz;
    float oblique=(radius+9.5)/root;
    // The upper flow travels faster than the lower liquid deck. Reduce
    // the extra drift before adding it to the small observer coordinate.
    vec2 offset=weather.xy/cloudPeriod-fract(breeze.xy*(1.5*options.x/cloudPeriod));
    vec2 p=offset+ray.xy*(1000.*d/cloudPeriod);
    float front=weatherNoise(p,ivec4(3,1,-1,5));                // det 16
    // Average the stochastic column toward the mean as the slant
    // path traverses independent crystal trails. This avoids projecting
    // a whole cloud bank as one narrow, parallel band at the horizon.
    float variance=1./(1.+.081*(oblique*oblique-1.));
    float humid=mix(.28,smoothstep(.35,.82,front),variance);
    float shear=weatherNoise(p+vec2(.37,.23),ivec4(5,1,-7,5)); // det 32
    p+=vec2(.035,.076)*(shear-.5)+vec2(.040,-.029)*(front-.5);
    float trails=weatherNoise(p,ivec4(7,3,-17,11));           // det 128
    p+=vec2(.004,.012)*(trails-.5);
    float wisps=weatherNoise(p,ivec4(13,5,-27,29));          // det 512
    float fibres=weatherNoise(p,ivec4(23,9,-59,155));        // det 4096
    // A 240 m layer integrates over the projected width of the fibres.
    // Approximate box filtering with a smooth variance falloff.
    vec3 width=abs(vec3(dot(ray.xy,vec2(-17,11)),dot(ray.xy,vec2(-27,29)),
                         dot(ray.xy,vec2(-59,155))))*(240.*oblique/cloudPeriod);
    vec3 filt=inversesqrt(1.+3.*width*width);
    float mass=.5+dot(filt*(vec3(trails,wisps,fibres)-.5),vec3(.39,.34,.27));
    float dense=mix(.19,smoothstep(.40,.86,mass),variance);
    float tau=(.009+.135*dense)*humid*oblique;
    return tau*smoothstep(.015,.14,ray.z)*smoothstep(0.,.36,dz)*smoothstep(0.,.32,weather.w);
}

float observerHeight(float k){
    float cosL=sqrt(max(1.e-6,1.-k*k));
    return radius*(k*k)/(cosL*(1.+cosL));
}

vec3 weatherSky(vec3 sky,vec3 ray,vec3 towardSun,float k){
    float h=observerHeight(k);
    float phaseCos=clamp(dot(ray,towardSun),-1.,1.);
    float slant;
    float ice=iceColumn(ray,h,slant);
    if(ice>0.){
        // Thin cloud single scattering with a normalized double HG
        // approximation and a diffuse lower hemisphere. Subtract the
        // fraction of molecular skylight incident from above the ice.
        const vec2 g=vec2(.76,-.28);
        vec2 den=1.+g*g-2.*g*phaseCos;
        vec2 phase=(.25/pi)*(1.-g*g)*inversesqrt(den)/den;
        float mu=max(0.,towardSun.z);
        vec3 highBeam=solarColor*exp(-(2.44*rayleigh+15.*ozone)/(mu+.035*exp(-10.*mu)))
                    *smoothstep(-.054,.012,towardSun.z);
        vec3 incident=highBeam*(mix(phase.x,phase.y,.11)+mu*(.09/pi))+.5*ambient.rgb;
        float molecular=exp(-h/8.);
        vec3 transmission=exp(-slant*(8.*(molecular-.30498)*rayleigh+
                                    1.2*(exp(-h/1.2)-.000365)*mieLoss));
        sky+=transmission*(1.-exp(-ice))*(incident-sky*(.30498/molecular));
    }

    // Replace part of the clear-sky return with light scattered into the
    // beam by the same humidity as mist.comp. At a distant tangent the
    // incoming path also includes an appreciable dry-air column.
    float wet=marineExtinction*marineColumn(h,ray.z,k);
    if(wet>.00001){
        float range=max(0.,-(radius+h)*ray.z);
        if(ray.z<-k)range=(radius+h)*k*k/(-ray.z+sqrt(max(0.,ray.z*ray.z-k*k)));
        vec3 beam=direct.rgb;
        vec3 source=beam*(dropletPhase(phaseCos)+max(0.,towardSun.z)*(.09/pi))+.5*ambient.rgb;
        vec3 through=exp(-range*(rayleigh*exp(-h/16.)+mieLoss*exp(-h/2.4)));
        sky=mix(sky,marineAlbedo*source,through*(1.-exp(-wet)));
    }
    return sky;
}
#endif

vec3 skyColor(sampler2D lut,vec3 ray,vec3 sun,float limb) {
    ivec2 size=textureSize(lut,0);
    int seam=skySeam(size.y);
    float q=dot(ray.xy,ray.xy)*dot(sun.xy,sun.xy);
    float c=dot(ray.xy,sun.xy)*inversesqrt(max(q,1.e-16));
    float x=sqrt(clamp(.5-.5*c,0.,1.))*float(size.x-1)+.5;
    float k=-sin(limb);
    float y;
    if(ray.z < -k){
        float base=k/(1.+sqrt(max(0.,1.-k*k)));
        float fraction=k/max(-ray.z+sqrt(max(0.,ray.z*ray.z-k*k)),1.e-8);
        float t=sqrt(clamp((fraction-base)/(1.-base),0.,1.));
        y=.5+t*float(seam-1);
    }else{
        float f=(asin(clamp(ray.z,-1.,1.))-limb)/(.5*pi-limb);
        y=float(seam)+.5+sqrt(max(0.,f))*float(size.y-seam-1);
    }
    vec3 sky=textureLod(lut,vec2(x,y)/vec2(size),0.).rgb;

#ifdef FLY_SCENE
    sky=weatherSky(sky,ray,sun,k);
#endif
    return sky;
}

// Expects Lens (view.glsl) and pi (sky.glsl). Unit normal irradiance.
// The camera halo is separate from the collimated stellar source.
const float sunRadius=.00465;
const float sunSine=sin(sunRadius);

float angularHalo(float chord2) {
    const float core2=.006*.006;
    return 1./(pi*log(1.+4./core2)*(chord2+core2));
}

float radialDisc(float chord2,float width) {
    float q=sunRadius+width;
    if(chord2>=q*q)return 0.;
    float area=sunRadius*sunRadius+.2*width*width;
    if(width>sunRadius){
        float q2=q*q;
        area=q2*q2*(4.*width-sunRadius)/(40.*width*width*width);
    }
    return smoothstep(-width,width,sunRadius-sqrt(chord2))/(pi*area);
}

float discWedge(vec2 a,vec2 b) { return a.x*b.y-a.y*b.x; }
float discSector(vec2 a,vec2 b) { return atan(discWedge(a,b),dot(a,b)+1.e-24); }

// Signed twice-area inside the unit disc swept out by edge a→b. A segment
// inside the circle contributes triangle area, outside contributes a sector.
float discEdge(vec2 a,vec2 b) {
    vec2 d=b-a;
    float aa=dot(d,d),bb=dot(a,d),cc=dot(a,a)-1.;
    float det=bb*bb-aa*cc;
    if(det<=0.)return discSector(a,b);
    float root=sqrt(det);
    vec2 t=clamp((-bb+vec2(-root,root))/aa,0.,1.);
    if(t.x>=t.y)return discSector(a,b);
    float area=(t.y-t.x)*discWedge(a,b);
    if(t.x>0.)area+=discSector(a,a+t.x*d);
    if(t.y<1.)area+=discSector(a+t.y*d,b);
    return area;
}

// Orthographic projection on the sun's tangent plane integrates
// cos(theta)*dΩ. Its curved pixel boundaries are linearized at the corners.
float pixelDisc(vec3 ray,vec3 sun,Lens camera,float halfPixel,float chord2) {
    float w=halfPixel*dot(ray,camera.forward.xyz);
    float outerEdge=sunSine+2.*w;
    if(chord2>outerEdge*outerEdge)return 0.;
    const float flux=1./(pi*sunSine*sunSine);
    float innerEdge=max(0.,sunSine-2.*w);
    if(chord2<innerEdge*innerEdge)return flux;
    vec3 right=w*camera.right.xyz;
    vec3 up=w*camera.up.xyz;
    vec3 axis=normalize(cross(sun,abs(sun.z)<.9?vec3(0,0,1):vec3(1,0,0)));
    mat2x3 tangent=mat2x3(axis,cross(sun,axis))/sunSine;
    vec2 a=(normalize(ray-right-up)-sun)*tangent;
    vec2 b=(normalize(ray+right-up)-sun)*tangent;
    vec2 c=(normalize(ray+right+up)-sun)*tangent;
    vec2 d=(normalize(ray-right+up)-sun)*tangent;
    float size=discWedge(a-c,b-d);
    float area=discEdge(a,b)+discEdge(b,c)+discEdge(c,d)+discEdge(d,a);
    return flux*clamp(area/size,0.,1.);
}

// direct.rgb is the disc-integrated beam above the planet limb. Since
// visible terrain already clips the image of the sun, unmask only the
// remaining part of that image. A lens halo sees the integrated beam.
float solarImage(vec3 ray,vec3 sun,Lens camera,float halfPixel,float limb,float haloShare) {
    vec3 v=ray-sun;
    float chord2=dot(v,v);
    float image=pixelDisc(ray,sun,camera,halfPixel,chord2);
    if(image>0. && sun.z<sin(limb)+sunRadius){
        float t=clamp((sin(limb)-sun.z)/(sunRadius*sqrt(max(1.e-8,1.-sun.z*sun.z))),-1.,1.);
        float visible=(acos(t)-t*sqrt(1.-t*t))/pi;
        image/=max(visible,1.e-4);
    }
#ifdef FLY_SCENE
    if(image>0.){
        float k=-sin(limb),h=observerHeight(k),slant;
        image*=exp(-marineExtinction*marineColumn(h,ray.z,k)-iceColumn(ray,h,slant));
    }
#endif
    return mix(image,angularHalo(chord2),haloShare);
}

// Retain the scalar footprint for observers without a camera basis.
const float haloFraction=.009;
float solarDisc(vec3 ray,vec3 sun,float pixelRadius) {
    float chord2=dot(ray-sun,ray-sun);
    return mix(radialDisc(chord2,pixelRadius),angularHalo(chord2),haloFraction);
}

float solarDisc(vec3 ray,vec3 sun,Lens camera,float pixelRadius,float limb) {
    return solarImage(ray,sun,camera,pixelRadius,limb,haloFraction);
}
