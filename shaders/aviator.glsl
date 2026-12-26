// Sweep v is the arc length in metres. Integrate the bellows' first
// harmonic over the pixel, retaining unresolved slopes as roughness.
void hoseSurface(inout vec3 n,inout vec3 base,inout float rough){
    float turns=details.y*(1./.0052);
    vec2 freq=vec2(dFdx(turns),dFdy(turns));
    float keep=exp2(-2.3732*dot(freq,freq));
    float angle=6.2831853*turns;
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,n),b=cross(n,dx);
    vec3 slope=(freq.x*a+freq.y*b)*sign(dot(dx,a));
    vec3 tangent=slope*inversesqrt(max(1.e-24,dot(slope,slope)));
    n=normalize(n+tangent*(.82*keep*sin(angle)));
    base=vec3(.012,.014,.014)*(1.+.49*keep*cos(angle));
    rough=.66-.23*keep*keep;
}

// Fixed material coordinates survive both hinge rotation and the bend
// blends. Widths below are in metres, including the thread pitch.
float pilotLine(float d, float halfWidth, float pixel){
    float w=max(1.e-6,pixel);
    return clamp((halfWidth+.5*w-abs(d))/w,0.,min(1.,2.*halfWidth/w));
}
float pilotWave(float phase, float footprint) {
    return sin(6.2831853*phase)*exp2(-2.3732*footprint*footprint);
}
float pilotNoise(vec2 p){
    uvec2 cell=uvec2(ivec2(floor(p)));
    const uint a=1597334677u,b=3812015801u;
    uvec4 h=cell.x*a+cell.y*b+uvec4(0u,a,b,a+b);
    h^=h>>16u;
    h*=2246822519u;
    h^=h>>13u;
    vec4 values=vec4(h>>8u)*(1./16777216.)-.5;
    vec2 f=fract(p);
    vec2 w=f*f*(3.-2.*f);
    vec2 row=mix(values.xz,values.yw,w.x);
    return mix(row.x,row.y,w.y);
}

// A covered seam has a dark folded edge and a lockstitch just inside.
// Once a stitch cycle is too small to resolve, keep its average coverage.
float pilotStitch(float distanceM,vec2 chart,vec2 pixel){
    float edge=pilotLine(distanceM,.0008,pixel.x);
    float thread=pilotLine(distanceM-.0021,.00038,pixel.x);
    float stitch=pilotWave(chart.y/.0034,pixel.y/.0034);
    return 1.-.39*edge+thread*(.15+.22*stitch);
}

// Use the physical height field before footprint filtering. This keeps
// the gradient free of nested derivatives at triangle edges.
void pilotBump(inout vec3 n,float h,float keep){
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,n),b=cross(n,dx);
    float det=dot(dx,a);
    vec3 slope=dFdx(h)*a+dFdy(h)*b;
    n=normalize(n-slope*(keep*sign(det)/max(1.e-14,abs(det))));
}
// A U-shaped return in the upper thread is visible at each needle
// puncture. Both projected widths approach their mean coverage.
float lockStitch(float d,float run,float width,float pixel){
    float row=pilotLine(d,.000391,width);
    float phase=fract(run/.0032)-.5;
    float turn=.179+(exp2(-142.*phase*phase)-.179)*
                   (1.-smoothstep(.00041,.0024,pixel));
    float thread=pilotLine(d,.000206,width);
    return 1.+.92*thread*(1.-.91*turn)-(.14+.34*turn)*row;
}

// 1951 overall. A turned glove pocket and two narrow pencil sleeves.
// The outer lockstitch sits in a puckered sewing channel. Above it,
// a separate horizontal row holds the doubled return at the mouth.
float pocketFace(int kind,vec2 p,vec2 pixel,inout vec3 base){
    vec2 h=kind==24?vec2(.059,.066):vec2(.018,.064);
    vec2 edge=h-abs(p);
    float mouth=p.y+h.y;
    bool longEdge=edge.x<edge.y;
    float d=min(edge.x,edge.y);
    float run=longEdge?p.y:p.x;
    vec2 pitch=longEdge?pixel:pixel.yx;
    float dart=mouth-.020;
    float inset=min(edge.x,h.y-p.y)-.0069;
    float nearest=lockStitch(d-.0019,run,pitch.x,pitch.y);
    float row=abs(dart)<abs(inset)?lockStitch(dart,p.x,pixel.y,pixel.x)
                                  :lockStitch(inset,run,pitch.x,pitch.y);
    float turn=pilotLine(d,.00076,pitch.x);
    float fold=pilotLine(dart,.00083,pixel.y);
    float wear=exp2(-d*d*29500.);
    float pinch=exp2(-163000.*(d-.0046)*(d-.0046));
    float pull=p.x*3.+p.y;
    float pucker=sin(587.*run+sin(73.*run)+101.*d);
    float near=1.-smoothstep(.003,.007,pitch.y);
    float mouthEdge=exp2(-dart*dart*111000.);
    float fan=sin(97.*pull+2.*sin(151.*p.y))*exp2(-2620.*mouth*mouth);
    base*=nearest*row*(1.+.39*wear-.58*turn-.19*fold-.34*pinch
                      +.115*near*wear*pucker+.127*fan-.09*mouthEdge);
    return .00063*wear*pucker-.00051*pinch+.00065*fan-.00048*mouthEdge;
}
// Port and starboard straps have independent length charts. The
// photographed parachute strap carries a vertical maker's stamp.
float shoulderSeam(int kind,vec2 p,vec2 pixel,float starboard,float nap,inout vec3 base){
    float width=kind==2?.0209:kind==16?.0234:kind==28?.0215:.0217;
    float d=width-abs(p.x);
    float wear=exp2(-47000.*d*d);
    float wale=pilotWave(p.y/.0027,pixel.y/.0027);
    float seat=pilotLine(d-.00245,.00073,pixel.x);
    float line=lockStitch(d-.00245,p.y,pixel.x,pixel.y);
    float rib=pilotLine(d-.00076,.00047,pixel.x);
    base*=line*(1.+.104*wale+.157*wear+.171*rib-.26*seat);
    if(kind==2&&starboard>0.){
        float row=(.328-p.y)/.018;
        float px=max(pixel.x,pixel.y)*(11.6/.0135);
        if(row>=0.&&row<5.&&abs(p.x)<.009&&px<7.){
            const uint codes[]=uint[](73u,82u,86u,73u,78u);
            vec2 q=vec2(p.x,.018*(.5-fract(row)));
            float ink=letter(codes[int(row)],q*(11.6/.0135),px,.8);
            base*=1.-(.78+.20*nap)*ink*(1.-smoothstep(3.,7.,px));
        }
    }
    if(kind==28||kind==29){
        float top=kind==28?.218:.093;
        float end=min(p.y,top-p.y);
        float hem=lockStitch(end-.004,p.x,pixel.y,pixel.x);
        float line2=lockStitch(d-.0059,p.y,pixel.x,pixel.y);
        float crossRun=kind==28?.057:.038;
        float r=p.y-.008;
        if(r>=0.&&r<crossRun&&d>.004) {
            float diagonal=abs(p.x)-(width-.004)*abs(2.*r/crossRun-1.);
            line2*=lockStitch(diagonal,p.y,pixel.x+pixel.y,pixel.y);
        }
        base*=hem*line2*(1.-.24*pilotLine(end,.0011,pixel.y));
    }
    float rolling=sin(363.*p.y+11.*p.x);
    return .00021*wear*rolling-.00028*exp2(-954000.*(d-.00245)*(d-.00245));
}

void oxidisedSlide(vec2 p,inout vec3 base,inout float rough,inout float metal){
    vec2 chart=p*vec2(.016,1.);
    float pixel=max(fwidth(chart.x),fwidth(chart.y));
    float wear=pilotNoise(chart*vec2(2083.,102.));
    float rub=pilotNoise(chart*vec2(6128.,1347.))*(1.-smoothstep(.00018,.00085,pixel));
    float polish=clamp(.24+.54*wear+.33*rub,0.,1.);
    base=mix(vec3(.076,.080,.075),vec3(.31,.296,.26),polish);
    rough=.474-.251*polish;
    metal=.89;
}

#ifdef PILOT_YARN
layout(binding=17) uniform sampler2D pilotYarn;
#endif

// Project the mean slope in metres into the moving surface. Derivatives
// of the garment blend and resolved yarn share one reciprocal Jacobian.
void clothBump(inout vec3 n,vec2 h){
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 a=cross(dy,n),b=cross(n,dx);
    float det=dot(dx,a);
    vec3 g=h.x*a+h.y*b;
    n=normalize(n-g*(sign(det)/max(1.e-14,abs(det))));
}
void coverallFabric(int kind,float side,inout vec3 n,inout vec3 base,inout float rough){
    bool belt=kind==2||kind==16||kind==28||kind==29;
    float width=kind==11?.371:kind==12?.486:kind==6?.302:.961;
    vec2 p=details.xy;
    if(!belt&&kind<22)p.x*=width;
    vec2 pixel=fwidth(p);
    float footprint=max(pixel.x,pixel.y);
    // Ends and picks per inch, with thirty-two cells in a periodic tile.
    vec2 count=belt?vec2(38.,32.):vec2(120.,66.);
    vec2 scale=count/(32.*.0254);
    vec2 dx=dFdx(p),dy=dFdy(p);
    float nap=pilotNoise(p*71.);
    float fleck=pilotNoise(p*vec2(288.,557.));
    vec2 shift=vec2(.00067*nap-.00008*fleck,.00012*fleck+.00019*nap);
#ifdef PILOT_YARN
    vec4 ply=textureGrad(pilotYarn,(p+shift)*scale,dx*scale,dy*scale);
#else
    vec4 ply=vec4(128.,128.,128.,32.)/255.;
#endif
    vec2 g=(ply.rg*255.-128.)*(1./127.);
    rough=max(0.,(ply.a*255.-1.)*(1./254.)-dot(g,g));
    // Cotton fibres are visible only at the last few zoom stops.
    // Two tilted populations follow the spin of each yarn family.
    if(footprint<.000051){
        vec2 q=p+shift;
        float a=pilotNoise(vec2(48400.*q.x-11270.*q.y,6210.*q.y));
        float b=pilotNoise(vec2(48400.*q.y+9680.*q.x,5430.*q.x));
        float fibres=mix(b,a,smoothstep(.363,.606,ply.b));
        float keep=1.-smoothstep(.000009,.000051,footprint);
        base*=1.+.59*fibres*keep;
    }
    float grain=.000036*fleck+.000127*nap;
    nap*=1.-smoothstep(.007,.018,footprint);
    fleck*=1.-smoothstep(.0012,.0038,footprint);
    base*=ply.b*(255./128.)*(1.+.192*nap+.144*fleck);
    float h=0.;
    if(kind==24||kind==25) {
        h=pocketFace(kind,p,pixel,base);
    } else if (kind==22||kind==23) {
        float d=(kind==23?.018:.030)-abs(p.x);
        base*=lockStitch(d-.0019,p.y,pixel.x,pixel.y);
        if(kind==22){
            float edge=.325-p.y;
            base*=lockStitch(edge-.0017,p.x,pixel.y,pixel.x);
            base*=1.-.091*pilotLine(edge-.006,.00032,pixel.y);
        }
    } else if(belt) {
        h=shoulderSeam(kind,p,pixel,side,nap,base);
    }else{
        float d=width*(.25-abs(details.x-.5));
        float a=abs(d);
        float contact=exp2(-63000.*d*d);
        float fade=exp2(-3900.*d*d);
        float tuck=sin(383.*p.y+92.*d+1.41*sin(83.*p.y));
        float tooth=lockStitch(a-.0024,p.y,pixel.x,pixel.y);
        float fold=lockStitch(a-.0054,p.y,pixel.x,pixel.y);
        base*=tooth*fold*(1.-.22*contact-.41*pilotLine(d,.00072,pixel.x)
                       +fade*(.164+.097*tuck*(1.-smoothstep(.004,.008,pixel.y))));
        if(kind!=6){
            float along=kind==0?p.y-1.11:p.y;
            float dart=sin(6.2831853*details.x);
            float grip=.5+.5*cos(6.2831853*details.x);
            float crease=sin(204.*p.y+3.1*dart+1.61*sin(69.*p.y));
            float gather=sin(143.*p.y-4.*dart+1.11*sin(127.*p.x));
            float compression=exp2(-32.*along*along)*(.32+.68*grip);
            h=.00099*(crease+.65*gather)*compression;
        }
        h+=.00062*fade*tuck-.00083*contact;
    }
    h+=grain;
    vec2 dh=vec2(dFdx(h),dFdy(h))*(1.-smoothstep(.005,.016,footprint));
    clothBump(n,dh+vec2(dot(g,dx),dot(g,dy)));
}

// The y chart runs along the gauntlet and the digits. Use the same
// leather at the heel and tip, with handling wear on the contact pads.
void gloveLeather(int kind,inout vec3 n,inout vec3 base,inout float rough){
    bool cuff=kind==13;
    float width=cuff?.257:kind==14?.066:.079;
    vec2 p=details.xy*vec2(width,cuff?1.:.104);
    vec2 pixel=fwidth(p);
    float d=width*(.25-abs(details.x-.5));
    float size=max(pixel.x,pixel.y);
    float grain=pilotNoise(p*412.);
    float dye=pilotNoise(p*93.);
    float atten=1.-smoothstep(.0008,.0032,size);
    float wear=cuff?smoothstep(-.075,-.022,p.y):.88;
    float pad=.5-.5*cos(6.2831853*details.x);
    float soil=wear*(.19+.44*pad+.19*dye);
    float stitch=pilotStitch(d,p,pixel);
    if(cuff) {
        stitch*=pilotStitch(p.y+.159,p.yx,pixel.yx);
        float draw=(p.y+.069)*149.;
        float elastic=pilotLine(draw,1.,pixel.y*149.);
        stitch*=1.-.092*elastic*(1.+pilotWave(p.x/.004,pixel.x/.004));
    }
    float grainTone=1.+.204*grain*atten+.154*dye*(1.-smoothstep(.003,.012,size));
    base=mix(vec3(.554,.498,.403),vec3(.255,.207,.140),soil)*stitch*grainTone;
    rough=.59-.106*wear-.074*dye;
    float h=.000168*grain+.000391*dye;
    if(cuff) {
        float draw=(p.y+.069)*24.;
        float curl=sin(6.2831853*details.x);
        h+=.00085*exp2(-draw*draw)*sin(11.*6.2831853*details.x+p.y*156.+curl);
    }
    pilotBump(n,h,atten);
}

// Antiderivative of a periodic wire. Integrating a footprint over a
// crossing converges to the mean wire area when the gauze is tiny.
vec2 wireIntegral(vec2 x){
    return floor(x)*.257+min(fract(x),.257);
}
void fittings(int kind,inout vec3 base,inout float rough,inout float metal){
    vec2 p=details.xy;
    float r=length(p);
    float w=fwidth(r);
    if(kind==21){
        // Herringbone webbing. Opposing twill directions meet at the
        // centre of the tape and fade to their area average.
        vec2 pixel=fwidth(p);
        float pitch=.00132;
        float twill=pilotWave((p.y+.77*abs(p.x))/pitch,(pixel.y+.77*pixel.x)/pitch);
        float seam=pilotStitch(.009-abs(p.x),p,pixel);
        base=vec3(.236,.176,.117)*(1.+.204*twill)*seam;
        rough=0.;
    }else if(kind==17){
        vec2 s=mat2(.973,-.231,.231,.973)*p/.00117;
        vec2 width=max(vec2(.001),fwidth(s));
        vec2 ab=(wireIntegral(s+.5*width)-wireIntegral(s-.5*width))/width;
        float coverage=ab.x+ab.y-ab.x*ab.y;
        float lip=pilotLine(r-.0137,.001,w);
        metal=1.;
        base=mix(vec3(.006,.007,.006)+vec3(.143,.151,.142)*coverage,
                 vec3(.261,.199,.114),lip);
        rough=.49-.19*lip;
    }else if(kind==18){
        base=vec3(.261,.199,.114);
        rough=.34;
        metal=.87;
    }else if(kind==19){
        float band=pilotLine(r-.0154,.0012,w);
        base=mix(vec3(.003,.004,.003),vec3(.086,.082,.041),band);
        rough=.8;
    }else{
        float bead=pilotLine(r-.0173,.00051,w);
        base=vec3(.009,.011,.014)*(1.+bead);
        rough=.335-.103*bead;
    }
}

// Equipment colours are linear reflectances. Material IDs are in
// wyvern.glsl and the textile chart is Kit in engine/aviator.cpp.
void pilotMaterial(int material, vec3 p, inout vec3 n, vec3 view, inout vec3 base,
                   inout float rough, inout float metal, inout float ao) {
    if (material == HELMET) {
        base = vec3(.51,.535,.536);
        rough = .285;
    } else if (material == VISOR) {
        base = vec3(.006,.009,.009);
        rough = .109;
    } else if (int(details.w+.5)==10) {
        hoseSurface(n,base,rough);
    } else if (int(details.w+.5)==27) {
        oxidisedSlide(details.xy,base,rough,metal);
    } else if (int(details.w+.5)==30) {
        vec2 p=details.xy*vec2(.031,1.);
        vec2 pixel=fwidth(p);
        float rib=pilotWave(p.y/.0019,pixel.y/.0019);
        base=vec3(.064,.061,.042)*(1.+.163*rib);
        rough=0.;
    } else if (int(details.w+.5)==26) {
        base=vec3(.033,.039,.047);
        rough=0.;
    } else if (int(details.w+.5)>=17&&int(details.w+.5)<=21) {
        fittings(int(details.w+.5),base,rough,metal);
    } else {
        const vec3 swatch[] = vec3[](
            vec3(.081,.099,.119), vec3(.042,.054,.062), vec3(.34,.303,.21),
            vec3(.009,.012,.014), vec3(.083,.081,.046), vec3(.226,.193,.137),
            vec3(.45,.238,.047), vec3(.53,.46,.34), vec3(.025,.018,.012),
            vec3(.12,.077,.034), vec3(.20,.20,.16));
        int kind=int(details.w+.5);
        base=swatch[kind==16||kind==29?1:kind==28?2:kind>=11?0:kind];
        rough=(kind==3 || kind==4 || kind==7 || kind==8) ? .56 : .8;
        if(kind==0||kind==2||kind==6||kind==11||kind==12||kind==16||kind>=22)
            coverallFabric(kind,p.x,n,base,rough);
        if(kind>=13&&kind<=15)gloveLeather(kind,n,base,rough);
    }
}

#include "cockpit_cloth.glsl"
bool pilotCloth() {
    int k=int(details.w+.5);
    return k==0||k==2||k==6||k==11||k==12||k==16||(k>=21&&k!=27);
}
vec3 pilotScatter(vec3 n,vec3 v,vec3 base,float nv,float nl,float ao,float rough,float accessSky){
    vec3 tint=.14*sqrt(max(base,vec3(0.)));
    vec3 diffuse=base*(1.-.75*tint);
    float z=grid.eye.z+relative.z;
    float gate=cloudLight(relative.xy,z)*airLight(occlusion,gridPoint(grid,relative.xy),z);
    float visible=aircraftSun(aircraftMap,relative,normalize(normal)*(gl_FrontFacing?1.:-1.));
    vec3 beam=direct.rgb*(gate*visible*nl);
    vec3 ground=vec3(.057,.062,.047)*max(.0,sun.z)/pi;
    vec3 dome=cloudAmbient(relative.xy,z);
    vec3 sky=mix(ground,dome,accessSky);
    vec3 skyFlux=dome+direct.rgb*(gate*max(0.,sun.z)/pi);
    vec3 bounce=(1.-ao)*((.0013+.0433*ao)*skyFlux+.0098*ao*ground);
    // In a pixel with residual slope variance s², project the second
    // moment onto the half vector and integrate the corrected lobe.
    float variance=rough;
    float loss=variance/(1.+variance);
    float a=1.-1.5*loss;
    float x=sqrt(nv);
    float uniformTerm=(1.+x*(4.367251-.723210*x))/(1.+x*(4.455123+3.839783*x));
    float lobe=a*fibreLobe(n,v,nv,nl)+(.5/pi)*loss/max(.0001,nv+nl-nv*nl);
    float hemi=a*fibreIntegral(nv)+uniformTerm*loss;
    return beam*(diffuse/pi+tint*lobe)+bounce*diffuse+
           sky*ao*(diffuse+tint*hemi);
}
