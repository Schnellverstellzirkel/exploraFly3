#version 460
#extension GL_GOOGLE_include_directive : require
#include "approach.glsl"
#include "approach_optics.glsl"
#include "coverage.glsl"
#include "solar.glsl"
#include "solar_receiver.glsl"
#include "roadway.glsl"
layout(location=0) in vec3 worldPos;
layout(location=1) in vec3 worldRel;
layout(location=2) in vec3 worldNormal;
layout(location=3) in vec4 coords;
layout(location=4) flat in int part;
layout(location=0) out vec4 hdr;

void main(){
    vec3 n=normalize(worldNormal);
    float dist=length(worldRel);
    vec3 dir=worldRel/max(1e-4,dist);
    vec3 v=-dir,l=sunlight.xyz;
    mat2 J=mat2(dFdx(worldPos.xy),dFdy(worldPos.xy));
    vec2 uv=coords.xy,foot=fwidth(uv);
    float h=coords.z,extent=coords.w;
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
        float seam=stripes(uv.x/.61,.048,foot.x/.61);
        float hem=stripes(uv.x/.61-.05,.033,foot.x/.61);
        float ridge=extent>0.?segment(uv.y,extent-.16,extent,foot.y):0.;
        paint=mix(vec3(.105,.114,.128),vec3(.74,.75,.73),h*h);
        paint*=(.92+.14*grain+.20*seam-.36*hem-.28*ridge);
        gloss=.29;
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
    vec3 sun=vec3(1.8,1.62,1.39)*ndl*structureVisibility(worldPos,plane);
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
