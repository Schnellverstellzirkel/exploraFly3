// Exposed edges on the sheet metal and on the spun bezels wear first.
// A chart follows the hardware, so polish never swims with the camera.
void panelFinish(int id,vec2 footprint,inout vec3 base,inout float rough,
                 inout float metal,inout vec3 n,inout float ao) {
    vec2 p=details.xy;
    vec3 localN=transpose(bodyAxes())*n;
    vec3 coat=vec3(1.);
    bool grip=material==LEATHER || material==ROCKER || material==DARK;
    float scale=grip?6.4:(material==INSTRUMENT?4.7:2.9);
    applyPaint(coat,rough,n,scale*localPos,localN);
    float edge=0.;
    if(id==32||id==35||id==36) {
        // The clipped perimeter and the thin, pressed fold around the
        // attachment face are measured in the part's own chart.
        vec2 halfSize=id==36?vec2(.05,.049):vec2(.155,.103);
        vec2 q=halfSize*(1.-abs(2.*p-1.));
        float distance=min(q.x,q.y);
        float px=max(1.e-6,2.*dot(halfSize,footprint));
        edge=1.-smoothstep(.00045,.0015+.46*px,distance);
        if(id==32)base=vec3(.102,.115,.118);
        if(id==36) {
            // An unpainted two-piece cover, slightly different alloys.
            base=vec3(.244,.246,.235)*mix(.62,1.,step(.468,p.y));
            float joint=stripe(p.y-.468,.003,footprint.y+.00001);
            base*=1.-.75*joint;
            rough=.48;
            metal=.51;
        } else {
            float ridge=stripe(distance-.0032,.00052,px);
            base*=1.-.23*ridge;
        }
    }
    if(id==33) {
        float gap=length(p)-.954;
        vec2 side=abs(p);
        float bore=length(side-.767);
        float shadow=1.-smoothstep(.01,.131,gap);
        shadow=max(shadow,1.-smoothstep(.049,.135,bore));
        ao*=1.-.47*shadow;
        float outer=1.-max(side.x,side.y);
        edge=1.-smoothstep(.0,.022,min(outer,abs(bore-.08)));
    }
    if(id==34||id==38) {
        // The outer shoulder wears through to metal in interrupted
        // arcs. The opening itself is blackened to reduce stray light.
        float lip=smoothstep(.269,.297,p.y);
        edge=max(lip,.42*stripe(p.y-.177,.005,.001+footprint.y));
        rough=mix(rough,.31,lip*.55);
        ao*=.52+.48*smoothstep(.148,.268,p.y);
    }
    float polish=clamp(.19+(coat.r-1.)*4.,0.,1.);
    float exposed=clamp(edge*(.032+.91*smoothstep(.16,.67,polish)),0.,1.);
    base*=mix(vec3(1),coat,grip?.64:1.);
    base=mix(base,vec3(.262,.241,.205),exposed);
    rough=mix(rough,.315,exposed);
    metal=mix(metal,.87,exposed);
}

// Local opening toward the canopy, plus the pilot occultation missing
// from the exterior probe. The unlit part receives a diffuse cabin bounce.
float reflectionAccess(vec3 reflected, float rough) {
    vec3 ray=transpose(bodyAxes())*reflected;
    float edge=(1.11-localPos.z)*2.;
    float blur=.12+.8*rough*rough;
    float sky=smoothstep(edge-blur,edge+blur,ray.z);
    vec3 pilot=vec3(0.,-.18,1.51)-localPos;
    float forward=dot(pilot,ray);
    vec3 miss=pilot-forward*ray;
    float diameter=length(miss);
    float clear=smoothstep(.081-.19*blur,.156+.19*blur,diameter);
    return sky*mix(1.,clear,smoothstep(.08,.27,forward));
}
