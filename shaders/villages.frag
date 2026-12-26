#version 460
#extension GL_GOOGLE_include_directive : require
#include "villages.glsl"
#include "air.glsl"
#include "shadow.glsl"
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
float random01(vec2 v){
    uvec2 q=uvec2(ivec2(floor(v)));
    uint z=q.x*1664525u+q.y*1013904223u+info.w;
    z^=z>>16;
    z*=0x7feb352du;
    z^=z>>15;
    return float(z>>8u)*(1./16777216.);
}
vec3 wallPigment(uint use,uint variant){
    vec3 red=vec3(.31,.039,.023),tar=vec3(.076,.043,.027);
    if(use==HOME){
        uint v=variant&15u;
        return v<10u?vec3(.64,.625,.577):v<12u?red:v<14u?vec3(.52,.322,.127):vec3(.236,.252,.252);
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

Material roof(vec3 p,vec3 pixel,vec4 m,uint use,uint variant,vec3 beam,inout vec3 n) {
    // Corrugated sheet roofs on service buildings. Half-lapped slate or clay courses
    // on dwellings. Variance falls off independently in the two surface directions.
    bool sheet=use==BARN || use==BOAT || use==STORE;
    bool clay=!sheet && use==HOME && ((variant>>3u)&7u)==3u;
    vec3 paint=sheet?vec3(.19,.198,.205):clay?vec3(.29,.084,.042):vec3(.091,.103,.119);
    float v=.65+.047*float((variant>>4)&15u);
    if(sheet && (variant&3u)==1u)v*=.48;
    Material mat=Material(paint*v,sheet?.42:.625,1.,1.,0.);
    float d=max(pixel.x,pixel.y);
    if(hasChimney(use,m))mat.lit=stackVisibility(p,beam,m,.032+.48*d);
    if(min(pixel.x,pixel.y)<.49){
        vec2 st=vec2(p.x,abs(p.y)/n.z);
        vec2 footprint=vec2(pixel.x,pixel.y/n.z);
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
        float tile=random01(st)-.5;
        float wear=(random01(st*vec2(.21,.17))-.5)*(1.-smoothstep(.95,4.,max(footprint.x,footprint.y)));
        mat.albedo*=1.+tile*.20*xDetail*yDetail+.13*wear-.36*rows-.26*seam;
        float roll=sheet?.23:clay?.26:.045;
        float bump=sin(6.2831853*st.x)*roll*xDetail;
        if(!sheet && !clay)bump*=yDetail;
        float stepEdge=(smoothstep(.87,1.,fract(st.y))-.06)*(sheet?0.:.18)*yDetail;
        n=normalize(n+vec3(bump,stepEdge*sign(p.y),-stepEdge*abs(n.y)/n.z));
        mat.rough+=.09*tile*xDetail*yDetail;
    }
    return mat;
}

Material facade(vec3 p,vec3 pixel,vec4 m,uint use,uint variant,vec3 viewLocal,vec3 beam,inout vec3 n) {
    bool end=abs(n.x)>.5;
    bool home=use==HOME || use==CABIN;
    bool barn=!home;
    float x=end?p.y:p.x,w=end?pixel.y:pixel.x;
    float halfWidth=(end?m.y:m.x)-.29;
    float h=m.z+m.w*(1.-abs(p.y)/m.y);
    float upper=h-p.z;
    float facing=dot(n,beam);
    float canopy=.29*max(beam.z,0.)/max(facing,.035);
    float light=smoothstep(canopy-.03-max(pixel.z,.018),canopy+.03+max(pixel.z,.018),upper);
    vec3 tint=wallPigment(use,variant);
    float ao=.55+.45*smoothstep(-.15,.85,upper);
    ao*=mix(.67,1.,smoothstep(-.25,.84,p.z));
    Material mat=Material(tint,.61,ao,light,0.);
    bool vertical=use==BARN || use==BOAT || use==STORE;
    float board=vertical?x:p.z;
    float pitch=vertical?.16:.148;
    float band=(vertical?w:pixel.z)/pitch;
    if(band<1.6){
        float t=board/pitch;
        float line=lineRepeat(t,.082,band);
        float shade=random01(vec2(floor(t),0.));
        float fine=1.-smoothstep(.19,1.35,band);
        mat.albedo*=(1.-.33*line)*mix(1.,.89+.19*shade,fine);
        vec3 slope=vertical?abs(n.yxz):vec3(0.,0.,1.);
        n=normalize(n+slope*((vertical?.147*sin(6.283185*t):.032-.18*line)*fine));
    }else mat.albedo*=.962;
    float edge=rect(halfWidth-abs(x),.13,w);
    mat.albedo=mix(mat.albedo,trim,.91*edge);
    float plinth=.26;
    float stone=1.-smoothstep(plinth-.5*pixel.z-.006,plinth+.5*pixel.z+.006,p.z);
    if(stone>0.){
        vec2 uv=vec2(x/.58,p.z/.24);
        uv.x+=.5*mod(floor(uv.y),2.);
        float roughness=(random01(uv)-.5)*(1.-smoothstep(.07,.38,max(w,pixel.z)));
        float joint=max(lineRepeat(uv.x,.026,w/.58),lineRepeat(uv.y,.06,pixel.z/.24));
        vec3 rock=vec3(.177,.163,.136)*(1.+.44*roughness-.26*joint);
        mat.albedo=mix(mat.albedo,rock,stone);
    }

    // Centre each bay in the available wall. Evaluate frame and pane coverage
    // analytically in the same coordinate system as the planking.
    float bays=max(1.,floor(2.*halfWidth/(home?2.87:3.58)+.5));
    float spacing=2.*halfWidth/bays;
    float f=x/spacing+.5*bays;
    float across=(fract(f)-.5)*spacing;
    float levels=home && m.z>=4.65?2.:1.;
    float levelHeight=levels>1.?min(3.,m.z*.5):min(3.,m.z);
    float tier=levels>1.?clamp(floor(p.z/levelHeight),0.,1.):0.;
    float sill=home?min(1.48,m.z*.55):min(m.z*.60,1.94);
    float y=p.z-(tier*levelHeight+sill);
    float paneH=min(home?.585:.355,levelHeight*.22);
    float paneW=min(home?.588:.451,spacing*.306);
    float openBay=(home||(!end && use==BARN && m.z>2.65))?1.:0.;
    float surround=lineRepeat(f-.5,2.*(paneW+.091)/spacing,w/spacing)*
        rect(y,paneH+.095,pixel.z)*openBay;
    float glass=lineRepeat(f-.5,2.*paneW/spacing,w/spacing)*rect(y,paneH,pixel.z)*openBay;
    float bars=max(lineRepeat(f-.5,.053/spacing,w/spacing),rect(y,.022,pixel.z));
    float edgeShade=1.-smoothstep(0.,.11,paneH-abs(y));
    float detail=1.-smoothstep(.13,.74,max(w,pixel.z));
    float recess=1.-.49*detail*edgeShade;
    float shade=random01(vec2(floor(f),tier));
    vec3 sash=(use==HOME && (variant&3u)==0u)?vec3(.137,.063,.029):trim;
    mat.albedo=mix(mat.albedo,sash,surround);
    mat.glass=glass*(1.-mix(.065,bars,detail));
    float curtain=abs(across+.18*(end?viewLocal.y:viewLocal.x)/max(.21,dot(viewLocal,n)));
    vec3 interior=mix(vec3(.012,.017,.021),vec3(.103,.091,.068),
                      detail*shade*smoothstep(.33,.51,curtain));
    mat.albedo=mix(mat.albedo,interior*recess,mat.glass);
    mat.rough=mix(mat.rough,.25,mat.glass);

    bool entrance=home && !end && n.y<0.;
    bool doubleDoor=barn && end && n.x>0.;
    if(entrance || doubleDoor){
        float doorX=entrance?.535:min(halfWidth*.78,2.1);
        float doorZ=entrance?min(2.24,m.z-.05):min(m.z+.35,3.55);
        float low=entrance?.17:-.13;
        float cy=p.z-(doorZ+low)*.5;
        float dh=(doorZ-low)*.5;
        float frame=rect(x,doorX+.099,w)*rect(cy,dh+.087,pixel.z);
        float door=rect(x,doorX,w)*rect(cy,dh,pixel.z);
        vec3 pigment=entrance?vec3(.133,.062,.032):mix(tint,iron,.42);
        float hinge=0.;
        if(entrance){
            float pane=rect(x,.35,w)*rect(cy-.31,.38,pixel.z);
            pigment=mix(pigment,vec3(.029,.044,.058),pane);
            hinge=rect(x-.39,.052,w)*rect(cy,.06,pixel.z);
        }else{
            float brace=rect((abs(x)/doorX-.5)*2.-cy/dh,.081,w*2./doorX+pixel.z/dh);
            pigment=mix(pigment,pigment*1.52,brace);
            float joint=rect(x,.027,w);
            hinge=max(joint,rect(abs(x)-doorX+.22,.22,w)*rect(abs(cy)-dh*.67,.049,pixel.z));
        }
        pigment=mix(pigment,iron,hinge);
        mat.albedo=mix(mix(mat.albedo,trim,frame),pigment,door);
        mat.glass*=1.-frame;
        if(entrance && hasPorch(use,m)){
            float t=(2.44-p.z)/max(.045,beam.z);
            float covered=rect(p.x+t*beam.x,1.39,w+.08)*rect(t*beam.y+.64,.69,pixel.y+.08);
            mat.lit*=1.-covered*step(0.,t);
        }
    }
    // A small loft vent on tall gables.
    if(end && m.w>1.8){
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
    uint use=info.z&255u,variant=(info.z>>8)&255u;
    uint face=(rule>>4)&15u,material=rule&15u;
    mat2 axes=villageAxes(info.x);
    vec3 n=faceNormal(face,m);
    vec3 beam=vec3(transpose(axes)*sun.xy,sun.z);
    float d=length(relative);
    vec3 v=-relative/max(.001,d);
    vec3 viewLocal=vec3(transpose(axes)*v.xy,v.z);
    Material mat=Material(trim,.57,.97,1.,0.);
    if(material==10u){
        n=normalize(unpackSnorm4x8(rule).yzw);
        vec3 dye=unpackUnorm4x8(info.y).rgb;
        mat.albedo=dye*dye;
        mat.ao=sq(localPos.w);
        mat.rough=face==2u?.385:face==1u?.87:.65;
        // Filter world-stable mottling and aggregate at the actual footprint.
        vec2 q=abs(n.z)>.63?p.xy:abs(n.x)>.71?p.yz:p.xz;
        float w=max(pixel.x,max(pixel.y,pixel.z));
        if(w<.91){
            float coarse=0.;
            vec2 tile=q/1.53;
            vec2 t=floor(tile),f=fract(tile);
            f=f*f*(3.-2.*f);
            coarse=mix(mix(random01(t),random01(t+vec2(1.,0.)),f.x),
                       mix(random01(t+vec2(0.,1.)),random01(t+1.),f.x),f.y)-.5;
            float medium=random01(q*5.7)-.5;
            float grain=random01(q*31.7)-.5;
            float finish=face==2u?.31:face==1u?.58:1.;
            mat.albedo*=1.+finish*(.31*coarse*(1.-smoothstep(.41,.91,w))+
                   .139*medium*(1.-smoothstep(.05,.18,w))+
                   .38*grain*(1.-smoothstep(.01,.038,w)));
            mat.rough+=.09*coarse;
        }
    }else if(material<=GABLE)mat=facade(p,pixel,m,use,variant,viewLocal,beam,n);
    else if(material==TILES)mat=roof(p,pixel,m,use,variant,beam,n);
    else if(material==SOFFIT){mat.albedo=vec3(.201,.159,.112);mat.ao=.51;}
    else if(material==FASCIA || material==TIMBER){
        mat.albedo=use==CABIN?vec3(.212,.153,.102):trim;
        if(material==FASCIA && face>=2u)mat.albedo*=.5;
    }else if(material==BRICK){
        float seam=lineRepeat(p.z/.083,.105,pixel.z/.083);
        mat.albedo=mix(vec3(.119,.078,.055),vec3(.222,.198,.155),seam);
    }else if(material==FOOTING)mat.albedo=vec3(.152,.136,.11);
    else {mat.albedo=iron;mat.rough=.353;}
    n=vec3(axes*n.xy,n.z);
    float h=grid.eye.z+relative.z+dropAt(relative.xy);
    vec2 cell=gridPoint(grid,relative.xy);
    vec3 diffuse=cloudAmbient(relative.xy,h);
    float lit=airLight(occlusion,cell,h)*cloudLight(relative.xy,h)*mat.lit;
    float nl=max(0.,dot(n,sun.xyz)),nv=max(.0001,dot(n,v));
    vec3 halfVector=normalize(v+sun.xyz);
    float nh=max(0.,dot(n,halfVector));
    // Height-correlated Smith / GGX. Add angular variance when pixel footprints
    // span several tiles to keep subpixel specular highlights stable in flight.
    float a=max(.069,sq(mat.rough));
    float a2=a*a;
    float dist=a2*invPi/sq(1.+(a2-1.)*nh*nh);
    float vis=.5/max(.0001,nl*sqrt(a2+(1.-a2)*nv*nv)+nv*sqrt(a2+(1.-a2)*nl*nl));
    float fresnel=.04+.96*pow5(1.-max(0.,dot(v,halfVector)));
    vec3 directLight=direct.rgb*(lit*nl)*(mat.albedo*(.96*invPi)+dist*vis*fresnel);
    vec3 bounce=vec3(.068,.073,.043)*(diffuse+direct.rgb*max(sun.z,0.)*invPi*lit);
    vec3 sky=mix(bounce,diffuse,.5+.5*n.z);
    vec3 light=directLight+mat.albedo*sky*mat.ao;
    vec3 reflected=reflect(-v,n);
    light+=mat.ao*mat.glass*mix(bounce,diffuse,smoothstep(-.26,.24,reflected.z))*(.043+.94*pow5(1.-nv));
    light=travel(scatter,through,gl_FragCoord.xy*pixelScale.xy,d,light);
    float hit=d;
    if(pixelScale.w>0.)cloudView(gl_FragCoord.xy*pixelScale.xy,-v,light,hit);
    color=vec4(light,min(65000.,hit/max(.0001,d*gl_FragCoord.w)));
}
