// Lookup coordinate shared by the sky builder and every observer.
// x measures horizontal separation from the sun, folded by mirror symmetry.
// Includes the solar image functions below. Callers include view.glsl first.
const float pi=3.14159265359;
const vec3 solarColor=vec3(1.,.982,.965);

// Allocate independent endpoint texels at the planet tangent. Ground is
// indexed by the distance to the first intersection relative to the tangent
// distance. This naturally increases resolution near a low-altitude horizon.
int skySeam(int rows) { return rows/3; }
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
    return textureLod(lut,vec2(x,y)/vec2(size),0.).rgb;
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
