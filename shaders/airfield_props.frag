#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "approach_optics.glsl"
#include "coverage.glsl"
#include "solar.glsl"
#include "solar_receiver.glsl"
#include "roadway.glsl"
#include "guidance.glsl"
layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

// Approximate a 24 inch standing seam by a folded 3 inch leg. In
// ground projection the cap shifts by height * tan(theta). A leg
// covers the interval swept by its edge. The flat sheet receives
// direct sunlight outside the union of the view and light intervals.
vec3 standingSeam(vec3 axis,vec3 n,vec3 v,vec2 uv,vec2 foot,vec3 base,float visibility){
    const float pitch=.6096, height=.0762, cap=.027, pan=pitch-cap;
    vec3 l=sunlight.xyz;
    float V=clamp(dot(n,v),.001,1.),L=clamp(dot(n,l),0.,1.);
    float vx=dot(axis,v),lx=dot(axis,l);
    float shift=height*vx/V;
    // Past the grazing limit only the cap and leg remain visible.
    float dv=clamp(shift,-pan,pan);
    float dl=height*lx/max(.001,L);
    float x=uv.x/pitch,fw=foot.x/pitch;
    float lid=stripes(x+dv/pitch,cap/pitch,fw);
    float side=stripes(x+.5*(dv-sign(dv)*cap)/pitch,abs(dv)/pitch,fw);
    float flatArea=max(0.,1.-lid-side);
    float lo=min(0.,min(dl,dv)),hi=max(0.,max(dl,dv));
    float occult=stripes(x+.5*(lo+hi)/pitch,min(1.,(cap+hi-lo)/pitch),fw);
    float direct=lid+min(flatArea,1.-occult);

    // Flat sheet, cap and edge have separate projected normals. The
    // exposed lip can still catch sun when the wider pan is in shadow.
    vec3 sky=vec3(.35,.410,.49);
    vec3 beam=vec3(1.07,.979,.847)*(1.04*visibility);
    // Crossed-string view factors for a long groove. By reciprocity
    // the legs share the remaining diffuse sky. Approximate one bounce
    // of the pan's light off the exposed flank.
    const float panSky=(sqrt(pan*pan+height*height)-height)/pan;
    const float legSky=pan*(1.-panSky)/(2.*height);
    vec3 sideSky=legSky*sky+(1.-legSky)*base*(sky+beam*L)*.70;
    float sideL=max(0.,lx*sign(dv));
    // At grazing angles a neighbouring cap also hides the bottom
    // of the leg. Only its exposed height needs to see sunlight.
    float lit=min(1.,max(pan,abs(shift))/max(.001,abs(dl)));
    float centre=.5*sign(dv)*cap-dv*(1.-.5*lit);
    float sideLit=stripes(x-centre/pitch,lit*abs(dv)/pitch,fw);
    vec3 diffuse=base*((lid+panSky*flatArea)*sky+side*sideSky
                     +beam*(direct*L+sideLit*sideL));
    float sum2=dot(l+v,l+v);
    const float alpha2=.24*.24;
    float sheetSpec=3.14159265*binderGGX(L,V,sum2,alpha2);
    float edgeSpec=3.14159265*binderGGX(sideL,abs(vx),sum2,alpha2);
    return diffuse+beam*(direct*L*sheetSpec+sideLit*sideL*edgeSpec);
}

void main(){
    vec3 n=normalize(worldNormal);
    float dist=length(worldRel);
    vec3 dir=worldRel/max(1e-4,dist);
    vec3 v=-dir,l=sunlight.xyz;
    mat2 J=mat2(dFdx(worldPos.xy),dFdy(worldPos.xy));
    vec2 uv=coords.xy,foot=fwidth(uv);
    float h=coords.z,extent=coords.w;
    // Recover the positive cladding u axis on both sides of a ridge.
    // Evaluate derivatives before the material branches.
    vec2 ux=dFdx(uv),uy=dFdy(uv);
    vec3 across=dFdx(worldRel)*uy.y-dFdy(worldRel)*ux.y;
    across*=sign(ux.x*uy.y-uy.x*ux.y);
    vec3 plane=n;
    if(part==12&&extent>0.){
        // The chord midpoint lies one apothem from the axis.
        n=normalize(n+vec3(-n.y,n.x,0.)*(uv.x/extent));
    }
    float ndl=max(0.,dot(n,l));
    float ndh=max(0.,dot(n,normalize(v+l)));
    float grain=vnoise(worldPos.xy*.31+worldPos.z*.4);
    vec3 paint=vec3(.087,.100,.109);
    float gloss=.10;
    float occlusion=1.;
    vec3 emit=vec3(0.);
    if(part==0||part==13){
        // Opposed folds on a sheet rib. Integrate both courses so a
        // distant panel retains its mean radiance through motion.
        float rate=1./.305;
        float bright=stripes(uv.x*rate,.068,foot.x*rate);
        float dark=stripes(uv.x*rate-.085,.080,foot.x*rate);
        paint=mix(vec3(.148,.157,.16),vec3(.57,.58,.58),h*h);
        paint*=.94+.10*grain+.27*bright-.33*dark;
        if(part==13){
            float strip=segment(uv.y,-1.51,-.72,foot.y)
                       *segment(uv.x,1.04,extent-1.04,foot.x);
            float mullion=stripes(uv.x/1.53,.042,foot.x/1.53);
            float pane=strip*(1.-mullion);
            paint=mix(paint,vec3(.069,.096,.11),pane);
            gloss+=.30*pane;
        }
    }else if(part==1){
        float ridge=extent>0.?segment(uv.y,extent-.16,extent,foot.y):0.;
        paint=mix(vec3(.073,.083,.101),vec3(.55,.57,.56),h*h);
        paint*=(.92+.14*grain-.28*ridge);
        vec3 axis=across*inversesqrt(max(1.e-14,dot(across,across)));
        vec3 col=standingSeam(axis,n,v,uv,foot,paint,structureVisibility(worldPos,plane));
        hdr=vec4(aerialPerspective(col,dir,dist),1.);
        return;
    }else if(part==2){
        // A wide sliding door has tall ribbed leaves. Smaller openings
        // take a horizontal roller shutter behind the same steel return.
        float pitch=extent/max(1.,round(extent/2.95));
        float seam=stripes(uv.x/pitch,.061/pitch,foot.x/pitch);
        float track=segment(uv.y,-.115,0.,foot.y);
        float rib=extent>11.5?stripes(uv.x/.305,.098,foot.x/.305)
                             :stripes(uv.y/.118,.084,foot.y/.118);
        paint=mix(vec3(.159,.174,.19),vec3(.431,.455,.46),h);
        paint*=(1.-.72*seam)*(1.-.34*rib)*(1.-.67*track)*(.83+.12*grain);
        occlusion=.82;
    }else if(part==5){
        if(h<.30){
            paint=vec3(.68,.375,.047);
        }else if(h<.70){
            // A small directional aperture, separate from the casing.
            float axis=smoothstep(.86,.99,-v.y);
            // The separation plane runs across the lens. Project on
            // its vertical axis so lateral motion preserves the cutoff.
            float white=smoothstep(-.00058,.00058,v.z+v.y*extent);
            emit=mix(vec3(2.4,.046,.017),vec3(3.3,3.1,2.7),white)*axis;
        }else{
            paint=vec3(.56,.62,.65);
            emit=vec3(.26,.26,.23);
        }
    }else if(part==6){
        float lap=stripes(uv.y*5.,.13,foot.y*5.);
        float spacing=extent/max(1.,round(extent/3.5));
        float window=stripes((uv.x-.5*spacing)/spacing,1.14/spacing,foot.x/spacing)
                   *segment(uv.y,-1.84,-.63,foot.y);
        vec3 plaster=mix(vec3(.35,.25,.19),vec3(.61,.58,.52),h);
        paint=mix(plaster*(.85+.17*grain-.17*lap),vec3(.042,.072,.10),window);
        gloss=.052+.42*window;
    }else if(part==7){
        float tab=stripes(uv.y/.157,.065,foot.y/.157);
        paint=mix(vec3(.102,.079,.066),vec3(.23,.25,.27),h*h);
        paint*=.74+.44*grain-.16*tab;
        gloss=.036;
    }else if(part==8){
        float frame=segment(uv.x,.06,extent-.06,foot.x)*segment(uv.y,-2.14,-.066,foot.y);
        float glass=segment(uv.x,.25,extent-.25,foot.x)*segment(uv.y,-.92,-.27,foot.y);
        float handle=segment(uv.x,.77,.94,foot.x)*segment(uv.y,-1.16,-1.12,foot.y);
        paint=mix(vec3(.051,.055,.063),vec3(.106,.133,.16)*(.75+h*.55),frame);
        paint=mix(paint,vec3(.035,.056,.073),glass)+handle*.36;
        gloss+=.29*glass;
    }else if(part==9){
        RoadFace street=roadFinish(worldPos,J,true);
        paint=mix(vec3(.28,.266,.245),street.base,street.coverage);
        float visibility=structureVisibility(worldPos,n);
        vec3 sky=vec3(.35,.410,.49);
        vec3 direct=vec3(1.07,.979,.847)*(1.04*ndl*visibility);
        vec3 diffuse=paint*(sky+direct);
        float ndv=clamp(dot(n,v),0.,1.);
        diffuse+=street.coverage*roadReflection(street,dir,diffuse,sky,direct,ndl,ndv);
        hdr=vec4(aerialPerspective(diffuse,dir,dist),1.);
        return;
    }else if(part==10){
        paint=vec3(.356,.347,.321)*(.76+.25*h+.19*(grain-.5));
        if(extent>0.){
            // Pale stone courses on the entrance piers.
            float bed=stripes(uv.y/extent,.011/extent,foot.y/extent);
            float chip=vnoise(worldPos.xy*4.2+worldPos.z*6.8);
            paint=vec3(.69,.637,.552)*(.80+.23*h+.19*(chip-.5));
            paint*=1.-.33*bed*(1.-abs(n.z));
        }
        gloss=.055;
    }else if(part==11){
        // Stripes are integral over the local cladding footprint, so the
        // marked sides keep their mean reflectance in a distant view.
        float rate=2./max(1.,extent);
        float white=extent>0.?stripes(.25+rate*uv.x,.5,rate*foot.x):h;
        paint=mix(vec3(.325,.029,.023),vec3(.78,.764,.72),white);
        if(h==.25)paint=vec3(.42,.26,.18); // Weathered antenna cover
        if(h==.5)paint=vec3(.76,.114,.018); // Orange fabric
        float joint=stripes(uv.x*3.333,.12,foot.x*3.333);
        if(extent>0.){
            // Sky obstruction at the soffit of the prefabricated wall.
            occlusion=.81-.25/(1.+12.*(2.67-uv.y)*(2.67-uv.y));
            paint*=.97-.16*joint;
        }
        paint*=.96+.07*grain;
        gloss=h==.5?.036:.14;
    }else if(part==14){
        paint=extent>0.?guidanceFace(uv,foot,extent,h>.5):vec3(.014,.017,.021);
        gloss=.18;
    }else if(part==12){
        paint=mix(vec3(.063,.067,.072),vec3(.76,.745,.68),h*h);
        gloss=.62-.30*h;
        if(extent>0.){
            float weld=stripes(uv.y/1.524,.009,foot.y/1.524);
            float skirt=segment(uv.y,-.1,.07,foot.y);
            paint*=.975+.05*grain-.16*weld-.22*skirt;
            occlusion=.71+.29*smoothstep(-.1,1.3,uv.y);
        }
    }
    if(part==0||part==2||part==6||part==8||part==13){
        occlusion*=1.-.27*segment(uv.y,-.32,0.,foot.y);
    }
    vec3 ambient=vec3(.43,.5,.61)*(.72+.28*n.z);
    vec3 beam=vec3(1.8,1.62,1.39);
    if(part==0||part==2||part==13){
        // Vertical cladding receives half a sky and the adjacent
        // ground's reflected irradiance in its lower hemisphere.
        ambient=.5*(vec3(.35,.410,.49)+vec3(.14,.143,.112));
        beam=vec3(1.07,.979,.847)*1.04;
    }
    vec3 sun=beam*ndl*structureVisibility(worldPos,plane);
    vec3 col=paint*(ambient*occlusion+sun)+sun*(gloss*pow(ndh,24.))+emit;
    if(part==12){
        // Broad sky and ground reflection in the rough finish. Keep
        // the direct solar term separate from the environment.
        vec3 r=reflect(-v,n);
        float horizon=smoothstep(-.22,.22,r.z);
        vec3 ground=vec3(.118,.101,.072);
        vec3 environment=mix(ground,.5*(ambient+skyLight(r)),horizon);
        float fresnel=.04+.24*pow(1.-clamp(dot(n,v),0.,1.),5.);
        col+=fresnel*(environment-paint*ambient)*occlusion;
    }
    hdr=vec4(aerialPerspective(col,dir,dist),1.);
}
