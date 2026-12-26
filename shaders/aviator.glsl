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
// The 1951 pattern had a glove pocket above the left knee. The narrow
// pencil pockets above the other knee and the left elbow face outwards.
float patchPocket(int kind,float side,vec2 p,inout vec3 base){
    bool sleeve=kind==11;
    bool pencil=sleeve||side>0.;
    vec2 h=pencil?vec2(.018,.064):vec2(.057,.061);
    vec2 q=sleeve?vec2(p.x-.285,p.y+.196)
                  :vec2(p.x-.243-(pencil?.055:-.011),p.y+.135);
    if(pencil&&!sleeve)q=mat2(.934,-.357,.357,.934)*q;
    vec2 d=h-abs(q);
    float nearest=min(d.x,d.y);
    vec2 pixel=fwidth(q);
    float w=max(1.e-6,max(pixel.x,pixel.y));
    float face=clamp(.5+nearest/w,0.,1.);
    float edge=pilotLine(nearest+.0007,.0011,w);
    float seam=pilotLine(nearest-.0036,.00055,w);
    float hem=pilotLine(q.y+h.y-.013,.00067,pixel.y);
    float stitches=pilotWave((d.y<d.x?q.x:q.y)/.0038,w/.0038);
    base*=1.-.54*edge+face*(.069+(.19+.23*stitches)*(seam+hem));
    return .0013*smoothstep(-.002,.003,nearest);
}
void coverallFabric(int kind,float side,inout vec3 n,inout vec3 base,inout float rough){
    bool belt=kind==2||kind==16;
    float width=kind==11?.371:kind==12?.486:kind==6?.302:.961;
    vec2 p=details.xy;
    if(!belt)p.x*=width;
    vec2 pixel=fwidth(p);
    float footprint=max(pixel.x,pixel.y);
    // Cloth that has passed the pixel footprint is represented by its
    // average yarn colour and a broad scattering lobe.
    vec2 frequency=belt?vec2(1040.,505.):vec2(1830.,1480.);
    vec2 freq=pixel*frequency;
    vec2 fibre=sin(6.2831853*frequency*p)*exp2(-2.3732*freq*freq);
    float nap=(1.-smoothstep(.007,.018,footprint))*pilotNoise(p*71.);
    base*=1.+dot(fibre,vec2(.082,.106))+.117*nap;
    rough=.79-.071*nap;
    if(belt) {
        float d=(kind==16?.023:.020)-abs(p.x);
        base*=pilotStitch(d,p,pixel);
        float rib=pilotWave(p.y/.0027,pixel.y/.0027);
        base*=1.+.072*rib;
    }else{
        if(kind!=6){
            float along=kind==0?p.y-1.11:p.y;
            float compression=exp2(-26.*along*along);
            float dart=sin(6.2831853*details.x);
            float bunch=sin(217.*p.y+3.1*dart)+.63*sin(147.*p.y-4.*dart);
            float h=.00081*bunch*compression;
            if(kind==12||(kind==11&&side<0.)) h+=patchPocket(kind,side,p,base);
            pilotBump(n,h,1.-smoothstep(.005,.016,footprint));
        }
        float d=width*(.25-abs(details.x-.5));
        base*=pilotStitch(d,p,pixel);
        float run=abs(d);
        base*=1.-.19*pilotLine(run-.004,.00038,pixel.x);
    }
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
        rough=.745;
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
    } else if (int(details.w+.5)>=22) {
        vec2 p=details.xy,pixel=fwidth(p);
        float d=(details.w>22.5?.018:.030)-abs(p.x);
        float hem=pilotStitch(d,p,pixel);
        if(details.w<22.5){
            float edge=.325-p.y;
            hem*=pilotStitch(edge,p.yx,pixel.yx);
            hem*=1.-.091*pilotLine(edge-.006,.00032,pixel.y);
        }
        float warp=pilotWave(p.y/.0018,pixel.y/.0018);
        base=vec3(.072,.086,.102)*hem*(1.+warp*.066);
        rough=.74;
    } else if (int(details.w+.5)>=17) {
        fittings(int(details.w+.5),base,rough,metal);
    } else {
        const vec3 swatch[] = vec3[](
            vec3(.072,.086,.102), vec3(.042,.054,.062), vec3(.34,.303,.21),
            vec3(.009,.012,.014), vec3(.083,.081,.046), vec3(.226,.193,.137),
            vec3(.45,.238,.047), vec3(.53,.46,.34), vec3(.025,.018,.012),
            vec3(.12,.077,.034), vec3(.20,.20,.16));
        int kind=int(details.w+.5);
        base=swatch[kind==16?1:kind>=11?0:kind];
        rough=(kind==3 || kind==4 || kind==7 || kind==8) ? .56 : .8;
        if(kind==0||kind==2||kind==6||kind==11||kind==12||kind==16)
            coverallFabric(kind,sign(p.x),n,base,rough);
        if(kind>=13&&kind<=15)gloveLeather(kind,n,base,rough);
    }
}
