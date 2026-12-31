// Airframe seams live on the material chart, in metres. Keep the nearest
// cross-seam and along-seam coordinates to filter both gap and fasteners.
struct Joint {float d;float run;float width;float pitch;};
#include "fastener.glsl"
#include "grime.glsl"
void seam(inout Joint j,float d,float run,float width,float pitch){
    if(abs(d)-.5*width < abs(j.d)-.5*j.width)j=Joint(d,run,width,pitch);
}
float band(float d,float width,float footprint){
    float w=max(.00001,footprint);
    return clamp((.5*(width+w)-abs(d))/w,0.,min(1.,width/w));
}
float boxDistance(vec2 p,vec2 size,float r){
    vec2 h=abs(p)-size+r;
    return length(max(h,0.))+min(0.,max(h.x,h.y))-r;
}
struct Cover {vec2 q;vec2 size;float d;float corner;float width;};
void hatch(inout Cover panel,vec2 q,vec2 size,float corner,float width){
    float d=boxDistance(q,size,corner);
    if(d<panel.d)panel=Cover(q,size,d,corner,width);
}
float skinHash(vec2 q){
    vec3 h=fract(q.xyx*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yzx+33.33);
    return fract((h.x+h.y)*h.z);
}
// Large panels tend to share the original baked finish. A cover that
// sees tools and replacement has its own paint age and edge treatment.
void panelFinish(inout vec3 base,inout float rough,vec3 p,Cover panel,float wd){
    if(material==WING){
        float x=abs(p.x),l=details.x;
        // Bound each paint lot by the same joints used for the skin.
        float bay=x<2.65?step(1.25,x)+step(1.956,x):
                  3.+step(3.781,x)+step(4.659,x)+step(5.658,x)+step(6.175,x);
        float row=step(.325,l)+step(x<2.65?.941:.864,l);
        float lot=skinHash(vec2(sign(p.x)*(bay+1.),row+21.))-.5;
        base*=1.+.094*lot;
        rough+=.066*lot;
    }
    if(panel.d<.08){
        float cover=paintEdge(panel.d,wd);
        float age=skinHash(panel.size*100.+sign(p.x)*9.);
        base*=1.+cover*(.18*age-.11);
        rough+=cover*(.112*age-.044);
    }
}

void lipWear(inout vec3 base,inout float rough,inout float metal,vec3 p,vec3 pixel,
             float edge,float wd,bool handled){
    if(abs(edge)>.003+.5*wd||wd>.023)return;
    // Chipped enamel first exposes a dull undercoat, then the alloy.
    // Filter the two along-surface scales as the panel recedes.
    float loss=.47*grimeWave(p,pixel,vec3(139.,-256.,347.))
              +.34*grimeWave(p,pixel,vec3(-736.,531.,-454.))
              +.19*grimeWave(p,pixel,vec3(-2016.,1148.,1683.));
    float chipped=smoothstep(handled?-.15:.28,.75,loss);
    float nick=band(edge-.00068,.0005+.002*chipped,wd)*chipped;
    float alloy=nick*smoothstep(.22,.91,chipped);
    base=mix(base,vec3(.195,.161,.084),nick);
    base=mix(base,vec3(.55,.565,.57),alloy);
    metal=mix(metal,.93,alloy);
    rough=mix(rough,.52,nick);
    rough=mix(rough,.295,alloy);
}
void bodyJoints(inout Joint j,inout Cover panel,vec3 p,float h,vec3 pixel,inout vec3 base,inout float rough){
    float y=p.y;
    if(y>2.42){
        // Removable cowl panels and the rolled intake lip.
        seam(j,y-3.928,h,.007,.097);
        seam(j,y-2.426,h,.006,.084);
        seam(j,h-.555,y,.004,.060);
        seam(j,h+.462,y,.005,.060);
        seam(j,h-1.024,y,.006,.056);
        if(h<-.5)hatch(panel,vec2(y-2.99,h+.772),vec2(.445,.152),.026,.004);
    }else if(y>-.54){
        seam(j,y-2.426,h,.006,.084);
        seam(j,y-1.92,h,.0038,.052);
        seam(j,y-1.158,h,.0036,.050);
        seam(j,y-.262,h,.0048,.062);
        seam(j,y+.54,h,.0036,.049);
        seam(j,h-.493,y,.004,.069);
        seam(j,h+.088,y,.0035,.055);
        seam(j,h+.526,y,.004,.048);
        if(y>1.92){
            hatch(panel,vec2(y-2.176,h-.047),vec2(.154,.103),.029,.005);
            hatch(panel,vec2(y-2.176,h-.298),vec2(.104,.062),.025,.004);
        }else if(y>1.12){
            hatch(panel,vec2(y-1.546,h-.12),vec2(.307,.198),.016,.005);
        }else if(y>.28){
            hatch(panel,vec2(y-.689,h+.294),vec2(.326,.137),.026,.005);
        }
        // Fuel cap and flush access latches.
        vec2 cap=vec2(y-1.38,h-.606);
        float r=length(cap);
        float w=max(pixel.y,pixel.z);
        base=mix(base,deck,.44*paintEdge(r-.080,w));
        base*=1.-.72*band(r-.084,.006,w);
        base*=1.-.77*band(cap.y,.011,w)*paintEdge(abs(cap.x)-.048,w);
    }else{
        seam(j,y+.54,h,.0036,.049);
        seam(j,y+1.174,h,.0031,.051);
        seam(j,y+2.665,h,.0068,.061);
        seam(j,y+4.602,h,.0045,.056);
        if(y< -2.665)seam(j,(fract((-y-2.665)/.646+.5)-.5)*.646,h,.0024,.048);
        seam(j,h-.429,y,.0034,.046);
        seam(j,h-.054,y,.0027,.055);
        seam(j,h+.395,y,.0031,.051);
        seam(j,h+.847,y,.0044,.061);
        if(y< -2.6){
            hatch(panel,vec2(y+2.976,h+.306),vec2(.203,.215),.035,.0055);
            hatch(panel,vec2(y+4.286,h+.326),vec2(.211,.153),.016,.004);
        }
        // The circular port on VZ749 carried a pale cover.
        vec2 port=p.yz-vec2(-2.409,.346);
        float r=length(port),w=max(pixel.y,pixel.z);
        base*=1.-.46*band(r-.158,.005,w);
        base=mix(base,pale*.925,paintEdge(r-.141,w));
        seam(j,r-.137,.137*atan(port.y,port.x),.0035,.0538);
    }
}
void wingJoints(inout Joint j,inout Cover panel,vec3 p,vec3 pixel,inout vec3 base,inout float rough,bool top){
    float x=abs(p.x),y=p.y,l=details.x,t=details.y;
    float w=max(pixel.x,pixel.y);
    // Fold joint, doublers and removable leading-edge panels.
    seam(j,x-2.65,y,.019,.082);
    seam(j,abs(x-2.65)-.097,y,.0045,.052);
    seam(j,x-6.175,y,.007,.052);
    seam(j,l-.325,x,.005,.046);
    if(x<2.65) {
        seam(j,x-1.25,y,.0037,.050);
        seam(j,x-1.956,y,.0033,.050);
        seam(j,t-.496,x,.008,.072);
        seam(j,l-.941,x,.0033,.053);
        hatch(panel,vec2(x-1.622,y-.666),vec2(.275,.265),.038,.0043);
        if(top){
            hatch(panel,vec2(x-2.243,y-.569),vec2(.198,.314),.021,.0038);
        }else{
            float door=length(vec2(x-1.126,y-.014))-.411;
            seam(j,door,y,.007,.072);
            hatch(panel,vec2(x-1.939,y-.012),vec2(.484,.166),.021,.006);
        }
    }else{
        seam(j,x-3.781,y,.0047,.050);
        seam(j,x-4.659,y,.0036,.048);
        seam(j,x-5.658,y,.0038,.048);
        seam(j,l-.864,x,.0037,.057);
        if(x<3.82){
            seam(j,y+.838,x,.010,.058);
            if(y<-.82){
                seam(j,x-2.70,y,.010,.058);
                seam(j,x-3.76,y,.010,.058);
            }
            hatch(panel,vec2(x-3.38,y+.515),vec2(.315,.286),.014,.0069);
        }else if(x<6.185){
            float hinge=y+.845-.245*(x-3.82);
            seam(j,hinge,x,.012,.055);
            if(hinge<0.){
                seam(j,x-3.82,y,.013,.047);
                hatch(panel,vec2(x-4.768,t-.099),vec2(.227,.095),.005,.0064);
                seam(j,t-.105,x,.0037,.039);
            }
        }
        if(top){
            vec2 q=vec2(x-4.424,y-.584);
            float r=length(q);
            base*=1.-.78*band(r-.089,.010,w);
            base=mix(base,vec3(.22,.024,.009),paintEdge(r-.065,w));
            base*=1.-.84*band(q.y,.019,w)*paintEdge(abs(q.x)-.047,w);
        }
    }
}
void tailJoints(inout Joint j,vec3 p){
    float x=abs(p.x),y=p.y,z=p.z;
    if(material==FIN){
        seam(j,y+6.242-.073*(z-1.),z,.013,.059);
        seam(j,y+5.865+.16*(z-2.2),z,.0038,.047);
        seam(j,z-2.521,y,.007,.051);
        seam(j,z-1.033,y,.004,.053);
        seam(j,z-1.774,y,.0037,.053);
    }else if(material==TAIL){
        seam(j,y+6.424,x,.011,.055);
        seam(j,x-2.825,y,.009,.048);
        seam(j,x-1.218,y,.004,.048);
        seam(j,y+5.348+.269*x,x,.0044,.044);
    }else{
        seam(j,z-.546,y,.004,.049);
        seam(j,y+6.137,z,.0037,.044);
    }
}

// Differential of a Gaussian groove after convolution with the pixel
// footprint. Height/width stay in surface metres. Resolved grooves
// perturb the normal; unresolved slopes broaden the specular lobe.
float slopeAt(float d,float sigma,float depth,float width){
    float variance=sigma*sigma+width*width*(1./12.);
    float k=inversesqrt(variance);
    return depth*sigma*d*k*k*k*exp2(-.721348*d*d/variance);
}
void skin(inout vec3 base,inout float rough,inout float metal,inout vec3 n,inout float ao,vec3 p,vec3 localN,vec3 pixel){
    Joint j=Joint(10.,0.,.003,.048);
    Cover panel=Cover(vec2(0),vec2(0),10.,0.,0.);
    if(material==BODY)bodyJoints(j,panel,p,details.x,pixel,base,rough);
    else if(material==WING)wingJoints(j,panel,p,pixel,base,rough,details.w==0.?localN.z>0.:details.w>0.);
    else if(material==TAIL||material==FIN||material==FINLET)tailJoints(j,p);
    else if(material==HOOD){
        if(p.y>3.){
            seam(j,p.y-4.456,p.z,.007,.071);
            seam(j,p.z+.05,p.y,.004,.070);
        }else{
            seam(j,details.y*.26-.014,p.y,.004,.051);
            seam(j,p.z+.113,p.y,.003,.048);
        }
    }else return;

    // A removable piece owns its entire interior, including the metal
    // between a captive stud and the next seam on the fixed airframe.
    bool access=panel.d-.5*panel.width < abs(j.d)-.5*j.width;
    vec2 inset=panel.size-max(.017,panel.corner*.61);
    vec2 counts=max(vec2(1.),round(inset*(2./.094)));
    vec2 spacing=2.*inset/counts;
    vec2 latch=vec2(0.);
    float seed=0.;
    if(access){
        vec2 side=abs(panel.q)-inset;
        bool vertical=side.x>side.y;
        vec2 onRow=clamp(round((panel.q+inset)/spacing),vec2(0.),counts)*spacing-inset;
        vec2 centre=vertical?vec2(sign(panel.q.x)*inset.x,onRow.y):vec2(onRow.x,sign(panel.q.y)*inset.y);
        latch=panel.q-centre;
        seed=skinHash(centre*109.+panel.size*353.);
        j=Joint(panel.d,vertical?panel.q.y:panel.q.x,panel.width,vertical?spacing.y:spacing.x);
    }

    // At Voronoi boundaries the nearest joint can change identity.
    // A coordinate jump there is not a physical slope. Bound derivatives
    // by the differential of the original, continuous material chart.
    vec2 across=vec2(dFdx(j.d),dFdy(j.d));
    float bound=1.33*max(length(pixel),length(fwidth(details.xy)));
    if(length(across)>bound)across=vec2(0.);
    float wd=max(.00005,length(across));
    float wa=clamp(length(vec2(dFdx(j.run),dFdy(j.run))),.00005,max(.00006,bound));
    float d=abs(j.d);
    panelFinish(base,rough,p,panel,wd);
    // The full joint includes both enamel shoulders. Only the centre
    // opens into a dark recess. Fold breaks and hinge slots stay open.
    float jointWidth=j.width;
    float moving=max(access?.42:0.,smoothstep(.0065,.011,jointWidth));
    float width=jointWidth*mix(.45,1.,moving);
    float gap=band(d,width,wd);
    float overlap=band(d-.61*jointWidth,.0027,wd);
    // Flush fasteners. Integrate both area and the ring as they recede.
    float radius=access?.00555:clamp(.047*j.pitch+.16*jointWidth,.0029,.0052);
    vec2 q=vec2(d-(.010+jointWidth*.93),(fract(j.run/j.pitch+.5)-.5)*j.pitch);
    vec2 footprint=vec2(wd,wa);
    // The fuselage chart uses normalized elliptical station height.
    // Move along a constant-y section to convert that coordinate back
    // to metres before constructing circular hardware on the skin.
    vec2 dyBody=vec2(dFdx(p.y),dFdy(p.y));
    vec2 dhBody=vec2(dFdx(details.x),dFdy(details.x));
    vec3 section=dFdx(p)*dyBody.y-dFdy(p)*dyBody.x;
    if(access){
        bool vertical=abs(panel.q.x)-inset.x>abs(panel.q.y)-inset.y;
        if(material==BODY){
            float scale=clamp(length(section)/max(1.e-12,abs(dhBody.x*dyBody.y-dhBody.y*dyBody.x)),.5,1.8);
            latch.y*=scale;
            footprint*=vertical?vec2(1.,scale):vec2(scale,1.);
        }
        q=vertical?latch:latch.yx;
    }
    float r=length(q);
    float wr=max(footprint.x,footprint.y);
    float head=discCoverage(q,radius,footprint);
    float rim=max(0.,head-discCoverage(q,.8*radius,footprint));
    float fade=smoothstep(.22,.70,wa/j.pitch);
    head=mix(head,band(q.x,2.*radius,wd)*1.57*radius/j.pitch,fade);
    rim=mix(rim,.36*head,fade);
    airWear(base,rough,p,localN,pixel,j,q,radius,footprint);
    // Cavities, polished lips and local dust use the same physical seams.
    base*=1.-mix(.42,.69,moving)*gap;
    base*=1.-.13*head-.28*rim;
    base+=vec3(.007,.007,.006)*overlap;
    lipWear(base,rough,metal,p,pixel,d-.5*j.width,wd,access);
    rough=clamp(rough+.16*gap+.085*rim-.07*head,.18,.84);
    ao*=1.-mix(.19,.53,moving)*gap-.13*rim;
    float sigma=.002+.46*width,depth=.00042+.15*width;
    float bevel=slopeAt(j.d,sigma,depth,wd);
    // E[slope^2] under the same Gaussian pixel as slopeAt. The resolved
    // mean bevel bends the reflection. The residual widens its GGX lobe
    // when the two shoulders of a narrow joint share a pixel.
    if(d<3.*sigma+wd){
        float inv=1./(sigma*sigma+wd*wd*(1./6.));
        float q2=d*d*inv,u=sigma*sigma*inv;
        float m2=depth*depth/(sigma*sigma)*sqrt(u)*(.5*(1.-u)+u*q2)*exp(-q2);
        float a=rough*rough;
        rough=sqrt(sqrt(min(1.,a*a+max(0.,m2-bevel*bevel))));
    }
    float ripple=slopeAt(j.d,.038,.00056,wd);
    float pin=-slopeAt(r,radius*.58,.00068,wr)*(1.-fade);
    vec2 radial=vec2(dFdx(r),dFdy(r));
    vec2 dh=across*(bevel+ripple)+radial*pin*step(length(radial),bound);
    // Nominal 11.1 mm countersunk head and 1.3 mm straight slot.
    // The slot and the bearing ring have different recess profiles.
    float tool=dot(latch,normalize(vec2(.38*(seed-.5),1.)));
    vec2 turn=vec2(dFdx(tool),dFdy(tool));
    if(access&&head>0.){
        float wt=clamp(length(turn),.00005,max(bound,.00006));
        float cut=band(tool,.0013,wt)*head;
        float contact=(.12+.66*seed)*head;
        float alloy=clamp(contact+.32*rim,0.,1.);
        base=mix(base,vec3(.31,.32,.32),alloy)*(1.-.93*cut-.33*rim);
        metal=mix(metal,.89,alloy)*(1.-cut);
        rough=mix(rough,.26+.08*seed,alloy)+.30*cut;
        ao*=1.-.75*cut;
        dh+=turn*(slopeAt(tool,.00046,.00061,wt)*head)*step(length(turn),bound);
        dh+=radial*(slopeAt(r-radius,.00041,.00043,wr)*(1.-fade))*step(length(radial),bound);
    }
    vec3 dx=dFdx(relative),dy=dFdy(relative);
    vec3 u=cross(dy,n),v=cross(n,dx);
    float det=dot(dx,u);
    vec3 grad=(dh.x*u+dh.y*v)/max(abs(det),1e-10);
    n=normalize(n-sign(det)*grad*min(1.,.51/max(.01,length(grad))));
}
