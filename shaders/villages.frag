#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"
#include "air.glsl"
#include "shadow.glsl"
#include "grove.glsl"
#include "caster.glsl"
layout(binding=8) uniform sampler2D aircraftMap;
#define CLOUD_LIGHT_BINDING 4
#include "cloudlight.glsl"
#include "mist.glsl"

layout(binding=3) uniform sampler2D occlusion;
layout(binding=5) uniform sampler3D scatter;
layout(binding=6) uniform sampler3D through;
#define CLOUD_VIEW_BINDING 7
#include "cloudview.glsl"
layout(location=0) in vec4 localPos;
layout(location=1) in vec3 relative;
layout(location=2) flat in uvec4 info;
layout(location=3) flat in uint rule;
layout(location=0) out vec4 color;

const vec3 trim=vec3(.62,.60,.52),iron=vec3(.041,.045,.047);
const float invPi=.318309886;
float sat(float v){return clamp(v,0.,1.);}
float sq(float v){return v*v;}
float pow5(float t){return sq(sq(t))*t;}

#include "villages_filter.glsl"
#include "villages_ggx.glsl"
float random01(vec2 v){
    uvec2 q=uvec2(ivec2(floor(v)));
    uint z=q.x*1664525u+q.y*1013904223u+(info.x^info.z);
    z^=z>>16;
    z*=0x7feb352du;
    z^=z>>15;
    return float(z>>8u)*(1./16777216.);
}
float mottling(vec2 tile){
    vec2 t=floor(tile),f=fract(tile);
    f=f*f*(3.-2.*f);
    return mix(mix(random01(t),random01(t+vec2(1.,0.)),f.x),
               mix(random01(t+vec2(0.,1.)),random01(t+1.),f.x),f.y)-.5;
}
vec3 wallPigment(uint use,uint style,uint variant){
    if(style==STYLE_SKYE){
        uint v=variant&15u;
        if(use==HOME||use==CABIN){
            // Hebridean lime-washed whitehouses and warm harled stone cottages.
            return v<10u?vec3(.59,.58,.54):v<14u?vec3(.50,.485,.44):vec3(.34,.325,.295);
        }
        // Raw Highland basaltic dry-stone byres and sheds.
        return v<6u?vec3(.195,.190,.175):v<12u?vec3(.155,.152,.144):vec3(.235,.218,.192);
    }
    if(style==STYLE_ICELAND){
        uint v=variant&15u;
        if(use==HOME||use==CABIN){
            // Bright painted corrugated-iron clad Icelandic farmhouses.
            return v<9u?vec3(.58,.585,.565):v<13u?vec3(.45,.475,.485):vec3(.53,.49,.41);
        }
        return v<8u?vec3(.34,.355,.365):vec3(.225,.068,.045);
    }
    vec3 red=vec3(.198,.036,.025)*(.85+.046*float((variant>>3)&7u));
    vec3 tar=vec3(.076,.043,.027);
    if(use==HOME){
        uint v=variant&15u;
        return v<10u?vec3(.56,.542,.484):v<12u?red:v<14u?vec3(.52,.322,.127):vec3(.236,.252,.252);
    }
    if(use==BARN)return (variant&7u)==0u?vec3(.232,.165,.118):red;
    if(use==CABIN)return (variant&3u)==0u?red:tar;
    if(use==BOAT)return (variant&1u)==0u?red:tar;
    return (variant&1u)==0u?vec3(.183,.128,.081):red;
}
vec3 faceNormal(uint face,vec4 m){
    if(face<6u){
        vec3 n=vec3(0);
        n[int(face>>1u)]=1.-float(face&1u)*2.;
        return n;
    }
    float s=(face&1u)==0u?1.:-1.;
    return normalize(vec3(0.,s*m.w,m.y))*(face>=8u?-1.:1.);
}

struct Material {
    vec3 albedo;
    float rough,ao,lit,glass;
};

// Local screen-space projected half-width and slope depth give a shadow
// distance on the roof plane for the raised stack.
float stackVisibility(vec3 p,vec3 sunLocal,vec4 m,float width){
    vec2 delta=p.xy-stackAnchor*m.xy;
    vec2 top=delta+sunLocal.xy*(max(0.,m.z+m.w+.98-p.z)/max(sunLocal.z,.045));
    vec2 segment=top-delta;
    vec2 q=delta+segment*sat(-dot(delta,segment)/max(dot(segment,segment),1e-6));
    float d=max(abs(q.x)-.27,abs(q.y)-.23);
    return smoothstep(-width,width,d);
}

Material roof(vec3 p,vec3 pixel,vec4 m,uint use,uint style,uint variant,vec3 beam,inout vec3 n,out vec2 ripple) {
    // Corrugated sheet roofs on service buildings and Icelandic farmsteads.
    // Half-lapped slate or clay courses on Norwegian and Scottish dwellings.
    bool sheet=style==STYLE_ICELAND || use==BARN || use==BOAT || use==STORE;
    bool clay=!sheet && style==STYLE_NORWAY && use==HOME && ((variant>>3u)&7u)==3u;
    vec3 paint;
    if(style==STYLE_ICELAND){
        uint c=(variant>>3u)&7u;
        // Iconic painted Icelandic corrugated iron: red, moss green, Nordic blue, charcoal.
        paint=c<3u?vec3(.30,.052,.036):c<5u?vec3(.058,.150,.082):c<7u?vec3(.058,.112,.175):vec3(.105,.112,.118);
    }else if(style==STYLE_SKYE){
        paint=sheet?((variant&3u)==0u?vec3(.21,.105,.068):vec3(.165,.170,.174)):vec3(.072,.080,.095);
    }else{
        // Profiled zinc, pre-painted anthracite and iron oxide finishes.
        uint finish=(variant>>2u)&7u;
        vec3 metal=finish<3u?vec3(.162,.168,.172):finish<7u?
                   vec3(.059,.065,.069):vec3(.147,.042,.026);
        paint=sheet?metal:clay?vec3(.222,.074,.042):vec3(.078,.088,.097);
    }
    float v=.65+.047*float((variant>>4)&15u);
    float serviceAge=random01(vec2(-17.,4.));
    if(style==STYLE_ICELAND)v=.82+.028*float((variant>>4)&15u);
    Material mat=Material(paint*v,sheet?.43+.19*serviceAge:.625,1.,1.,0.);
    // The overlap and the fastener rails are physical scales independent
    // of the fine corrugations. Water follows the fall line, pooling at
    // eaves and staining under joints, bolt heads and chimney flashing.
    vec2 flow=vec2(p.x+m.x,abs(p.y)/n.z);
    vec2 filterSize=vec2(pixel.x,pixel.y/n.z);
    float exposed=max(0.,flow.y*n.z/m.y);
    // Broad runoff and weathering remain visible from a plane after
    // individual courses merge. Age both sides in a shared roof frame.
    float runoff=mottling(flow*vec2(.65,.12));
    float bloom=mottling(p.xy*.29);
    float wear=(.16+.26*serviceAge)*(1.-smoothstep(.65,2.4,max(pixel.x,pixel.y)));
    mat.albedo*=1.+wear*(runoff+.65*bloom-.42*exposed*exposed);
    mat.rough+=.09*wear*runoff;
    float facing=sign(p.y);
    vec2 panel=vec2(6.*.172,1.14);
    float relief=1.-smoothstep(.17,1.13,filterSize.x);
    if(sheet && relief>0.){
        float join=lineRepeat(flow.x/panel.x,.028,filterSize.x/panel.x);
        float rail=lineRepeat((flow.y-.14)/panel.y,.041,filterSize.y/panel.y);
        float bolt=lineRepeat((flow.x-.044)/.516,.085,filterSize.x/.516)*rail;
        float id=floor(flow.x/panel.x);
        float oxidation=random01(vec2(id,14.+facing))-.5;
        float run=mottling(flow*vec2(4.2,.43)+vec2(.0,facing*18.));
        float stain=(.32+.68*exposed)*serviceAge;
        float streak=(1.-smoothstep(.04,.31,filterSize.x))*run;
        float wet=stain*(.17+.42*join+.46*streak);
        mat.albedo*=1.+relief*(.37*oxidation-.47*join-.08*rail-.46*bolt-.43*wet);
        mat.rough+=relief*(.14*oxidation+.16*wet+.027*rail);
        // Slight sheet bow rotates each anisotropic lobe about the purlin.
        float slope=relief*(.042*oxidation+.019*streak+.012*sin(5.51*flow.y));
        n=normalize(n+vec3(.65*slope,slope*facing,-slope*abs(n.y)/n.z));
    }
    if(hasChimney(use,m)){
        vec2 delta=p.xy-stackAnchor*m.xy;
        float plume=(1.-smoothstep(.17,.41+.37*exposed+pixel.x,abs(delta.x)))*
                    smoothstep(.13,.41,delta.y)*(1.-smoothstep(.52,2.4,pixel.x));
        mat.albedo*=1.-plume*.25;
        mat.rough+=plume*.064;
    }
    float d=max(pixel.x,pixel.y);
    float roll=sheet?.23:clay?.26:.045;
    float transfer=0.;
    if(hasChimney(use,m))mat.lit=stackVisibility(p,beam,m,.032+.48*d);
    if(min(pixel.x,pixel.y)<.49){
        vec2 st=flow;
        vec2 footprint=filterSize;
        vec2 pitch=sheet?vec2(.172,1.08):clay?vec2(.224,.33):vec2(.32,.273);
        st/=pitch;
        footprint/=pitch;
        float rows=sheet?0.:lineRepeat(st.y,.052,footprint.y);
        float offset=sheet||clay?0.:.5*mod(floor(st.y),2.);
        st.x+=offset;
        float xDetail=1.-smoothstep(.28,1.2,footprint.x);
        float yDetail=1.-smoothstep(.35,1.15,footprint.y);
        float seam=lineRepeat(st.x,sheet?.13:.038,footprint.x);
        if(!sheet && !clay)seam=mix(.038,seam,yDetail);
        float tile=random01(st+vec2(.0,42.*facing))-.5;
        float wear=(random01(vec2(floor(st.x),2.))-.5)*xDetail;
        float age=.5+.5*abs(p.y)/m.y;
        mat.albedo*=1.+tile*.22*xDetail*yDetail+.119*wear*age-.38*rows-.26*seam;
        if(!sheet){
            // Fine slate clefts and the dark lap just below each course.
            float bleed=lineRepeat(st.y-.061,.097,footprint.y);
            float joint=rect(m.x-abs(p.x)-.048,.052,pixel.x);
            mat.albedo*=1.-.19*bleed-.29*joint;
            mat.albedo+=vec3(.004,.003,.001)*age;
        }
        transfer=ridgeTransfer(footprint.x);
        if(!sheet && !clay)transfer*=yDetail;
        float bump=sin(6.2831853*st.x)*roll*transfer;
        float stepEdge=(lineRepeat(st.y+.052,.103,footprint.y)-.103)*(sheet?0.:.115)*yDetail;
        n=normalize(n+vec3(bump,stepEdge*sign(p.y),-stepEdge*abs(n.y)/n.z));
        mat.rough+=.09*tile*xDetail*yDetail;
    }else{
        mat.albedo*=sheet?1.-.26*.13:(1.-.38*.052-.26*.038)*(1.-.19*.097);
        if(!sheet)mat.albedo+=vec3(.004,.003,.001)*.75;
    }
    // The shallow slate profile has <1% relative directional error at
    // full minification, so use the cheaper single lobe there.
    ripple=vec2((sheet||clay)?sq(roll)*(1.-sq(transfer)):0.,sheet?2.45:1.9);
    return mat;
}

Material facade(vec3 p,vec3 pixel,vec4 m,uint use,uint style,uint variant,vec3 viewLocal,vec3 beam,inout vec3 n) {
    bool end=abs(n.x)>.5;
    bool home=use==HOME || use==CABIN;
    bool barn=!home;
    float x=end?p.y:p.x,w=end?pixel.y:pixel.x;
    float halfWidth=(end?m.y:m.x)-.29;
    float h=m.z+m.w*(1.-abs(p.y)/m.y);
    float upper=h-p.z;
    float facing=dot(n,beam);
    float canopy=.29*max(beam.z,0.)/max(facing,.035);
    float light=facing<=0.?0.:
        smoothstep(canopy-.03-max(pixel.z,.018),canopy+.03+max(pixel.z,.018),upper);
    vec3 tint=wallPigment(use,style,variant);
    float ao=.55+.45*smoothstep(-.15,.85,upper);
    ao*=mix(.67,1.,smoothstep(-.25,.84,p.z));
    float baseRough=style==STYLE_SKYE?(home?.78:.86):style==STYLE_ICELAND?.48:.61;
    Material mat=Material(tint,baseRough,ao,light,0.);
    vec3 face=end?vec3(sign(n.x),0.,0.):vec3(0.,sign(n.y),0.);
    if(style==STYLE_SKYE){
        if(!home){
            // Coursed Highland dry-stone byre masonry across the full facade.
            vec2 uv=vec2(x/.54,p.z/.23);
            uv.x+=.5*mod(floor(uv.y),2.);
            float detail=1.-smoothstep(.08,.44,max(w,pixel.z));
            float stoneVar=(random01(uv)-.5)*detail;
            float joint=max(lineRepeat(uv.x,.045,w/.54),lineRepeat(uv.y,.08,pixel.z/.23));
            mat.albedo*=1.+.42*stoneVar-.32*joint;
            n=normalize(n+vec3(0.,0.,(.11*sin(6.283185*uv.y))*detail));
        }else if(max(w,pixel.z)<.89){
            // Lime-harled whitehouse plaster with gentle rendered stone grain.
            float harl=mottling(vec2(x*1.6,p.z*1.6));
            float fine=1.-smoothstep(.12,.89,max(w,pixel.z));
            mat.albedo*=1.+.085*harl*fine;
            mat.rough+=.05*harl*fine;
        }
    }else{
        bool vertical=style==STYLE_ICELAND || use==BARN || use==BOAT || use==STORE;
        float board=vertical?x:p.z;
        float pitch=style==STYLE_ICELAND?.095:(vertical?.16:.148);
        float band=(vertical?w:pixel.z)/pitch;
        if(band<1.6){
            float t=board/pitch;
            float line=lineRepeat(t,style==STYLE_ICELAND?.11:.082,band);
            float shade=random01(vec2(floor(t),0.));
            float fine=1.-smoothstep(.19,1.35,band);
            mat.albedo*=(1.-(style==STYLE_ICELAND?.18:.33)*line)*mix(1.,.89+.19*shade,fine);
            vec3 slope=vertical?abs(n.yxz):vec3(0.,0.,1.);
            n=normalize(n+slope*((vertical?(style==STYLE_ICELAND?.18:.147)*sin(6.283185*t):.032-.18*line)*fine));
        }else mat.albedo*=.962;
    }
    if(max(w,pixel.z)<.89){
        // Runoff marks are tied to the boards and elongated down the wall.
        float rain=mottling(vec2(x*1.23,p.z*.26));
        float width=1.-smoothstep(.19,.89,max(w,pixel.z));
        // Exposed end grain absorbs more water than coated heartwood.
        float splash=1.-smoothstep(.02,.84+rain*.28,p.z);
        float sheltered=1.-smoothstep(.05,.70,upper);
        float grain=mottling(((barn||style==STYLE_ICELAND)?vec2(x,p.z):vec2(p.z,x))*vec2(19.,.87));
        grain*=1.-smoothstep(.019,.12,max(w,pixel.z));
        mat.albedo*=1.+width*(.196*rain+.147*grain-.26*splash-.09*sheltered);
        mat.rough+=width*(.08*rain+.057*grain+.08*splash);
    }
    vec3 cornerTrim=style==STYLE_SKYE?(home?vec3(.13,.135,.14):vec3(.17,.165,.155)):trim;
    float edge=rect(halfWidth-abs(x),.13,w);
    mat.albedo=mix(mat.albedo,cornerTrim,(style==STYLE_SKYE?.55:.91)*edge);
    float plinth=home?localPos.w+.085:.26;
    float stone=1.-smoothstep(plinth-.5*pixel.z-.006,plinth+.5*pixel.z+.006,p.z);
    if(stone>0.){
        vec2 uv=vec2(x/.58,p.z/.24);
        uv.x+=.5*mod(floor(uv.y),2.);
        float roughness=(random01(uv)-.5)*(1.-smoothstep(.07,.38,max(w,pixel.z)));
        float joint=max(lineRepeat(uv.x,.026,w/.58),lineRepeat(uv.y,.06,pixel.z/.24));
        vec3 rock=vec3(.177,.163,.136)*(1.+.44*roughness-.26*joint);
        mat.albedo=mix(mat.albedo,rock,stone);
        n=normalize(mix(n,face,stone));
    }

    // Keep an odd number of bays at the entrance. The centre bay holds
    // the door downstairs and a normal light above. Higher gables can
    // accommodate a reduced pair of loft windows between roof slopes.
    bool entrance=home && !end && n.y<0.;
    float pitchX=home?2.54+.12*float((variant>>3)&3u):3.58;
    float bays=entrance?2.*floor(halfWidth/pitchX+.17)+1.:
        max(1.,floor(2.*halfWidth/pitchX+.5));
    float spacing=2.*halfWidth/bays;
    float f=x/spacing+.5*bays;
    float levels=home && m.z>=4.37?2.:1.;
    float levelHeight=levels>1.?min(3.,m.z*.5):min(3.,m.z);
    float tier=levels>1.?clamp(floor(p.z/levelHeight),0.,1.):0.;
    float sill=home?min(1.49,levelHeight*.55):min(m.z*.60,1.94);
    float y=p.z-(tier*levelHeight+sill);
    float paneH=min(home?.655:.355,levelHeight*.228);
    float paneW=min(home?(use==CABIN?.644:.505):.451,spacing*.306);
    bool opening=home||(!end && use==BARN && m.z>2.65);
    bool loft=end && home && m.z+m.w>4.51 && m.w>1.17;
    float target=max(m.z+.06*m.w,levels*levelHeight+1.05);
    float spare=m.y*(1.-(target+.78-m.z)/m.w);
    loft=loft && spare>1.29;
    float openBay=opening?1.:0.;
    if(entrance && tier==0.)openBay*=1.-rect(x,spacing*.5,w);
    if(loft && p.z>target-.87){
        // Use the finite loft width to prevent phantom repeats at either gable end.
        spacing=spare>2.16?2.31:2.1;
        f=x/spacing+(spare>2.16?1.:.5);
        openBay=rect(x,spare>2.16?2.06:.92,w);
        tier=2.;
        paneW=.434;
        paneH=.516;
        y=p.z-target;
    }
    float detail=1.-smoothstep(.085,.56,max(w,pixel.z));
    if(openBay>.0 && abs(y)<paneH+.21+pixel.z){
        float across=(fract(f)-.5)*spacing;
        float surround=lineRepeat(f-.5,2.*(paneW+.108)/spacing,w/spacing)*
            rect(y,paneH+.101,pixel.z)*openBay;
        float glass=lineRepeat(f-.5,2.*paneW/spacing,w/spacing)*rect(y,paneH,pixel.z)*openBay;
        float shade=random01(vec2(floor(f),tier));
        vec3 sash=(use==HOME && (variant&3u)==0u)?vec3(.143,.079,.047):trim;
        float scl=home?.08:.042;
        vec2 faceV=vec2(end?viewLocal.y:viewLocal.x,viewLocal.z)/
            max(.21,abs(end?viewLocal.x:viewLocal.y));
        vec2 faceL=vec2(end?beam.y:beam.x,beam.z)/max(.09,facing);
        vec2 window=vec2(across,y)-scl*faceV*detail;
        // Intersect the ray at a recessed glass plane, while the casing
        // and overhanging drip sill remain at the outside wall.
        vec2 clearance=vec2(paneW,paneH)-abs(window);
        float reveal=1.-smoothstep(-.032,.02+.45*max(w,pixel.z),min(clearance.x,clearance.y));
        vec2 ray=window+scl*faceL;
        float jamb=rect(ray.x,paneW,w+.013)*rect(ray.y,paneH,pixel.z+.013);
        float divider=home?.036:.024;
        float verticalBar=rect(window.x,divider,w);
        float section=home && (variant&8u)!=0u?.32*paneH:0.;
        float horizontal=rect(window.y-section,.027,pixel.z);
        if(home && (variant&32u)==0u)
            horizontal=rect(abs(window.y)-.333*paneH,.019,pixel.z);
        float bars=max(verticalBar,horizontal);
        float sillFace=rect(across,paneW+.157,w)*rect(y+paneH+.092,.044,pixel.z);
        float sillShadow=rect(across+.061*faceL.x,paneW+.144,w)*
            rect(y+paneH+.135+.038*faceL.y,.038*max(.12,faceL.y),pixel.z);
        float casing=rect(abs(across)-paneW-.071,.014,w)*rect(y,paneH+.096,pixel.z);
        mat.albedo=mix(mat.albedo,sash*(1.-.24*casing),surround);
        mat.albedo=mix(mat.albedo,sash*.88,sillFace*detail);
        mat.lit*=1.-detail*.86*sillShadow;
        mat.albedo=mix(mat.albedo,.52*sash,reveal*detail*glass);
        mat.glass=glass*(1.-mix(.095,max(reveal,bars),detail));
        mat.lit*=1.-detail*glass*(1.-jamb);
        mat.ao*=1.-.24*glass*detail*reveal;
        float curtain=abs(window.x-faceV.x*.195);
        float fabric=.7+.21*sin(38.*curtain)*(1.-smoothstep(.029,.17,w));
        // Vary the open curtain width per room. The recess and fabric
        // parallax stay attached to the window as the observer moves.
        float draw=mix(1.05,.10,smoothstep(.2,.94,shade))*paneW;
        float cloth=smoothstep(draw-.04-w,draw+.07+w,curtain)*detail;
        vec3 interior=mix(vec3(.014,.019,.022),vec3(.163,.147,.117)*fabric,cloth);
        mat.albedo=mix(mat.albedo,interior,mat.glass);
        mat.rough=mix(mat.rough,.25,mat.glass);
        n=normalize(mix(n,face,surround));
    }
    bool doubleDoor=barn && end && n.x>0.;
    if(entrance || doubleDoor){
        float doorX=entrance?.535:min(halfWidth*.78,2.1);
        float low=localPos.w-.006;
        float doorZ=entrance?min(low+2.071,m.z-.05):min(m.z+.35,low+3.68);
        float cy=p.z-(doorZ+low)*.5;
        float dh=(doorZ-low)*.5;
        float frame=rect(x,doorX+.099,w)*rect(cy,dh+.087,pixel.z);
        float door=rect(x,doorX,w)*rect(cy,dh,pixel.z);
        vec3 pigment=entrance?vec3(.133,.062,.032):mix(tint,iron,.42);
        float hinge=0.;
        if(entrance){
            float pane=rect(x,.35,w)*rect(cy-.37,.38,pixel.z);
            float joint=max(rect(x,.021,w),rect(cy-.37,.018,pixel.z));
            float panel=rect(abs(x)-.205,.162,w)*rect(cy+.47,.322,pixel.z);
            float recess=rect(abs(x)-.205,.134,w)*rect(cy+.47,.293,pixel.z);
            pigment*=1.-.38*panel+.42*recess;
            pigment=mix(pigment,vec3(.029,.044,.058),pane*(1.-joint));
            hinge=max(rect(x-.37,.085,w)*rect(cy+.06,.02,pixel.z),
                      rect(x-.435,.038,w)*rect(cy+.095,.065,pixel.z));
        }else{
            float brace=rect((abs(x)/doorX-.5)*2.-cy/dh,.081,w*2./doorX+pixel.z/dh);
            pigment*=1.+.69*brace-.32*lineRepeat(x/.157,.09,w/.157);
            float joint=rect(x,.027,w);
            hinge=max(joint,rect(abs(x)-doorX+.22,.22,w)*rect(abs(cy)-dh*.67,.049,pixel.z));
        }
        pigment=mix(pigment,iron,hinge);
        mat.albedo=mix(mix(mat.albedo,trim,frame),pigment,door);
        mat.glass*=1.-frame;
        n=normalize(mix(n,face,frame));
        if(entrance && hasAwning(use,m,localPos.w)){
            float porchZ=p.z-localPos.w+.175;
            float t=(2.48-porchZ)/max(.045,beam.z-.18*beam.y);
            float q=-t*beam.y;
            float covered=rect(p.x+t*beam.x,1.39,w+.08)*rect(q-.64,.69,pixel.y+.08);
            float pillar=1.16/max(.035,-beam.y);
            covered=max(covered,rect(abs(p.x+pillar*beam.x)-1.14,.065,w+.06)*
                                    rect(porchZ+pillar*beam.z-1.11,1.12,pixel.z+.09));
            float trim=trimScale(dot(lens.forward.xyz,relative)*pixelScale.z);
            mat.lit*=1.-covered*step(0.,t)*trim;
            mat.ao*=1.-.34*trim*rect(x,1.34,.42)*rect(porchZ-1.27,1.14,.41);
        }
    }
    // A small loft vent on tall gables.
    if(end && !loft && m.w>1.8){
        float a=rect(x,home?.406:.48,w)*rect(p.z-m.z-.35*m.w,.406,pixel.z);
        float louvre=lineRepeat(p.z/.12,.37,pixel.z/.12);
        mat.albedo=mix(mat.albedo,iron*(.7+1.39*louvre),a);
    }
    return mat;
}

void main(){
    vec3 p=localPos.xyz;
    vec3 pixel=max(fwidth(localPos.xyz),vec3(.0002));
    vec4 m=villageMeasures(info.y);
    uint use=info.z&15u,style=(info.z>>4u)&7u,variant=(info.z>>8)&255u;
    uint face=(rule>>4)&15u,material=rule&15u;
    mat2 axes=villageAxes(info.x);
    vec3 n=faceNormal(face,m);
    vec3 beam=vec3(transpose(axes)*sun.xy,sun.z);
    float d=length(relative);
    vec3 v=-relative/max(.001,d);
    vec3 viewLocal=vec3(transpose(axes)*v.xy,v.z);
    Material mat=Material(trim,.57,.97,1.,0.);
    vec2 ripple=vec2(0.);
    if(material==STRUCTURE){
        n=normalize(unpackSnorm4x8(rule).yzw);
        vec3 dye=unpackUnorm4x8(info.y).rgb;
        mat.albedo=dye*dye;
        mat.ao=sq(localPos.w);
        mat.rough=face==2u?.385:face==1u?.87:.65;
        // Filter world-stable mottling and aggregate at the actual footprint.
        vec2 q=abs(n.z)>.63?p.xy:abs(n.x)>.71?p.yz:p.xz;
        float w=max(pixel.x,max(pixel.y,pixel.z));
        if(w<.91){
            float coarse=mottling(q/1.53);
            float medium=random01(q*5.7)-.5;
            float grain=random01(q*31.7)-.5;
            float finish=face==2u?.31:face==1u?.58:1.;
            mat.albedo*=1.+finish*(.31*coarse*(1.-smoothstep(.41,.91,w))+
                   .139*medium*(1.-smoothstep(.05,.18,w))+
                   .38*grain*(1.-smoothstep(.01,.038,w)));
            mat.rough+=.09*coarse;
        }
    }else if(material<=GABLE)mat=facade(p,pixel,m,use,style,variant,viewLocal,beam,n);
    else if(material==TILES)mat=roof(p,pixel,m,use,style,variant,beam,n,ripple);
    else if(material==SOFFIT){mat.albedo=vec3(.201,.159,.112);mat.ao=.51;}
    else if(material==FASCIA || material==TIMBER){
        mat.albedo=style==STYLE_SKYE?vec3(.125,.130,.136):use==CABIN?vec3(.212,.153,.102):trim;
        if(material==FASCIA && face>=2u)mat.albedo*=.5;
        if(material==TIMBER){
            float along=abs(p.x)-1.14;
            float porchZ=p.z-localPos.w+.175;
            float upper=1.-smoothstep(.021,.19,2.18-porchZ);
            mat.ao*=.79-.22*upper;
            // Direct sun blocked by the broad wall behind the rail.
            vec2 wallHit=p.xz+beam.xz*((-m.y+.29-p.y)/max(.017,beam.y));
            if(beam.y>.0 && abs(wallHit.x)<m.x && wallHit.y<m.z)mat.lit=0.;
            if(hasAwning(use,m,localPos.w)&&porchZ<2.17){
                vec2 hit=p.xy+beam.xy*((2.135+localPos.w-p.z)/max(.04,beam.z));
                mat.lit*=1.-rect(hit.x,1.41,.054+pixel.x)*rect(hit.y+m.y+.37,.73,.05+pixel.y);
            }
            mat.albedo*=1.-.18*rect(along,.016,pixel.x)*rect(porchZ-.47,.052,pixel.z);
        }
    }else if(material==BRICK){
        vec2 st=p.xy-stackAnchor*m.xy;
        float bed=p.z/.083;
        float along=abs(n.x)>.5?st.y:st.x;
        float foot=abs(n.x)>.5?pixel.y:pixel.x;
        float offset=mod(floor(bed),2.)*.5;
        float seam=lineRepeat(bed,.105,pixel.z/.083);
        float joint=lineRepeat(along/.23+offset,.045,foot/.23);
        joint=mix(joint,.045,smoothstep(.04,.12,pixel.z));
        float soot=smoothstep(.55,.93,p.z-m.z-m.w);
        mat.albedo=mix(vec3(.119,.078,.055),vec3(.222,.198,.155),max(seam,joint))*(1.-.39*soot);
        float roofLevel=m.z+m.w*(1.-abs(p.y)/m.y);
        float flashing=smoothstep(-.09,.03,roofLevel+.13-p.z);
        mat.albedo=mix(mat.albedo,iron*1.52,flashing);
        mat.rough=mix(.69,.41,flashing);
    }else if(material==FOOTING || material==BOARDS){
        bool plank=material==BOARDS;
        if(((rule>>8)&15u)>=4u && n.z>.5)n=normalize(vec3(-localPos.w,0.,1.));
        float opening=1.-smoothstep(.04,.24,max(pixel.x,pixel.y));
        vec2 wallHit=p.xz+beam.xz*((-m.y+.29-p.y)/max(.017,beam.y));
        if(beam.y>.0 && abs(wallHit.x)<m.x && wallHit.y<m.z)mat.lit=0.;
        if(plank){
            float line=lineRepeat(p.y/.136,.073,pixel.y/.136);
            mat.albedo=vec3(.193,.126,.069)*(1.-.45*line+.21*(random01(vec2(floor(p.y/.136),1))-.5)*opening);
            if(hasAwning(use,m,localPos.w)){
                vec2 hit=p.xy+beam.xy*((2.135+localPos.w-p.z)/max(.04,beam.z));
                mat.lit*=1.-rect(hit.x,1.41,.05+pixel.x)*rect(hit.y+m.y+.37,.73,.05+pixel.y);
            }
        }else{
            float grain=(random01(p.xy*15.+p.z*4.)-.5)*opening;
            mat.albedo=vec3(.141,.136,.121)*(1.+.22*grain);
            if(abs(n.z)<.5){
                float bead=lineRepeat((p.z+.05)/.18,.18,pixel.z/.18);
                mat.albedo*=.78-.38*bead;
            }
        }
        mat.ao=.7+.3*smoothstep(.13,.93,abs(p.y+m.y));
    }else{
        mat.albedo=iron;
        mat.rough=.353;
        uint part=(rule>>8)&15u;
        if(material==CAP && part==2u && abs(n.z)>.5){
            n=normalize(n+vec3(0.,-.18*sign(n.z),0.));
            float seam=lineRepeat(p.x/.322,.051,pixel.x/.322);
            mat.albedo*=1.-.43*seam;
        }else if(material==CAP && part==0u){
            float line=lineRepeat(p.x/.29,.048,pixel.x/.29);
            mat.albedo*=1.-.38*line;
        }else if(material==GUTTER){
            mat.albedo*=1.+.47*lineRepeat(p.z/1.49,.029,pixel.z/1.49);
        }
    }
    n=vec3(axes*n.xy,n.z);
    float h=grid.eye.z+relative.z+dropAt(relative.xy);
    vec2 cell=gridPoint(grid,relative.xy);
    float clearSky;
    vec3 diffuse=cloudAmbient(relative.xy,h,clearSky);
    float sunlight=airLight(occlusion,cell,h)*cloudLight(relative.xy,h);
    float lit=sunlight*mat.lit;
    // The projected crown and aircraft shadow receivers share the ground's
    // world space. Only the beam is attenuated. The sky still lights a wall.
    if(lit>.001){
        float coverage;
        float trees=groveSun(relative,n,coverage);
        lit*=mix(1.,trees,coverage)*planeShade(aircraftMap,relative,n);
    }
    float nl=max(0.,dot(n,sun.xyz)),nv=max(.0001,dot(n,v));
    vec3 halfVector=v+sun.xyz;
    halfVector*=inversesqrt(max(1.e-10,dot(halfVector,halfVector)));
    float nh=max(0.,dot(n,halfVector));
    // Height-correlated Smith / GGX. Add angular variance when pixel footprints
    // span several tiles to keep subpixel specular highlights stable in flight.
    float a=max(.069,sq(mat.rough));
    float a2=a*a;
    float specular;
    if(ripple.x>.00017 && nl>0.){
        vec3 t=vec3(axes[0],0.);
        t=normalize(t-n*dot(t,n));
        vec3 projections=vec3(dot(t,v),dot(t,sun.xyz),dot(t,halfVector));
        specular=ridgeReflection(vec3(nv,nl,nh),projections,a2,ripple.x,ripple.y);
    }else{
        float dist=a2*invPi/sq(1.+(a2-1.)*nh*nh);
        float vis=.5/max(.0001,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
        specular=nl*dist*vis;
    }
    float fresnel=.04+.96*pow5(1.-max(0.,dot(v,halfVector)));
    vec3 directLight=direct.rgb*lit*(mat.albedo*(.96*invPi*nl)+specular*fresnel);
    // Wall irradiance from a Lambertian ground plane whose sunny part
    // starts at distance w is proportional to z / sqrt(z² + w²). The
    // eave's direct visibility on a wall is independent of this integral.
    float fieldSun=sunlight;
    if(material<=GABLE){
        vec2 grade=transpose(axes)*unpackSnorm4x8(info.z).zw;
        float z=max(.08,p.z-dot(grade,p.xy));
        float width=max(0.,.29-m.z*dot(beam,faceNormal(face,m))/max(.05,beam.z));
        fieldSun*=z*inversesqrt(z*z+width*width);
    }
    vec3 bounce=vec3(.068,.073,.043)*(diffuse+direct.rgb*max(sun.z,0.)*invPi*fieldSun);
    vec3 sky=bounce*(.5-.5*n.z)+incidentSky(n,diffuse,clearSky);
    vec3 light=directLight+mat.albedo*sky*mat.ao;
    vec3 reflected=reflect(-v,n);
    light+=mat.ao*mat.glass*mix(bounce,diffuse,smoothstep(-.26,.24,reflected.z))*(.043+.94*pow5(1.-nv));
    light=travel(scatter,through,gl_FragCoord.xy*pixelScale.xy,d,light);
    float hit=d;
    if(pixelScale.w>0.)cloudView(gl_FragCoord.xy*pixelScale.xy,-v,light,hit);
    color=vec4(light,min(65000.,hit/max(.0001,d*gl_FragCoord.w)));
}
