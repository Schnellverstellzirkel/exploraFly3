#include "stencil_filter.glsl"

// Exact interval overlap, including a stripe narrower than a pixel.
float stencilBox(vec2 d,vec2 h,vec2 pixel){
    return band(d.x,2.*h.x,pixel.x)*band(d.y,2.*h.y,pixel.y);
}

void boardingSteps(inout vec3 base,inout float rough,inout vec3 n,vec2 p,vec2 dx,vec2 dy){
    vec2 pixel=sqrt(dx*dx+dy*dy);
    // The pair of port kick-in steps are located by stripes from the sill.
    bool high=p.x>.15;
    vec2 q=p-(high?vec2(.345,.644):vec2(-.092,.218));
    float span=high?.301:.727;
    float stripe=stencilBox(q-vec2(0.,.068+.5*span),vec2(.011,.5*span),pixel);
    base=mix(base,black,stripe);
    if(abs(q.x)>.115||abs(q.y)>.115)return;
    vec2 v=q*vec2(1.,1.09);
    float r=length(v);
    float d=max(r-.074,-v.y);
    vec2 g=-v.y>r-.074?vec2(0.,-1.09):v*vec2(1.,1.09)/max(.0001,r);
    float w=length(vec2(dot(g,dx),dot(g,dy)));
    float gap=band(d,.0035,w);
    float along=band(v.x,.132,pixel.x);
    float lip=along*band(v.y-.009,.0076,1.09*pixel.y);
    // Recessed push door and rolled lower tread. Differentiate their
    // filtered height on the body chart, then project onto the skin.
    vec2 slope=g*slopeAt(d,.00275,.00145,w);
    slope.y+=1.09*along*slopeAt(v.y-.009,.003,-.00095,1.09*pixel.y);
    vec3 tilt=bodyAxes()*vec3(0.,slope);
    n=normalize(n*(1.+dot(n,tilt))-tilt);
    base*=1.-.77*gap;
    base=mix(base,vec3(.31,.33,.32),lip);
    rough+=.18*gap-.065*lip;
}

float walkArea(vec2 p,vec2 inv,float outset){
    // The two rectangles meet exactly at the step. The upper and lower
    // limits shift with paint width, the root and open end stay fixed.
    vec2 high=clamp(.5+(vec2(2.486+outset,1.343)-p)*inv,0.,1.);
    vec2 low=clamp(.5+(vec2(.692,-.928-outset)-p)*inv,0.,1.);
    vec2 join=clamp(.5+(vec2(1.590+outset,-.181-outset)-p)*inv,0.,1.);
    return (high.x-low.x)*(high.y-join.y)+(join.x-low.x)*(join.y-low.y);
}
void wingWalk(inout vec3 base,inout float rough,vec2 p,vec2 pixel){
    // Integrate the whole stepped mask, then subtract its inset. A single
    // footprint may cover several strokes and the space between them.
    vec2 inv=1./max(pixel,vec2(.000001));
    float inner=walkArea(p,inv,-.0095);
    float line=walkArea(p,inv,.0095)-inner;
    base=base*(1.-line-.055*inner)+black*line;
    rough+=.085*inner+.035*line;
}

void serviceMarks(inout vec3 base,inout float rough,vec3 p,vec3 localN,vec3 pixel,inout vec3 n){
    // Derivatives before any position-dependent branch. Use explicit LOD
    // throughout the sparse, differently oriented charts.
    vec3 dpdx=dFdx(p),dpdy=dFdy(p);
    vec2 q,dx,dy,scale=vec2(1.);
    vec3 tint=black;
    int plate;
    bool rightHalf=false;
    float side=sign(p.x),x=abs(p.x);
    if(material==BODY){
        dx=dpdx.yz;
        dy=dpdy.yz;
        scale.x=side;
        if(p.y>-.54&&p.y<.85){
            if(p.x<0.&&p.y>-.23&&p.y<.52)boardingSteps(base,rough,n,p.yz,dx,dy);
            if(p.y<-.205){
                // Inverted 9-inch warning, on the tangent below each rail.
                plate=8;
                vec3 up=vec3(-.60570*side,.02346,.79535);
                q=vec2(p.y+.374,dot(up,p-vec3(.46414*side,-.374,.963)));
                dx.y=dot(up,dpdx);
                dy.y=dot(up,dpdy);
            }else if(p.z>.83){
                if(p.y<.32){
                    if(p.x>0.)return;
                    plate=4;
                    q=p.yz-vec2(.094,.98);
                }else{
                    plate=p.x<0.?0:1;
                    q=p.yz-vec2(.54,.971);
                }
                tint=white;
                scale.y=1.29;
            }else{
                plate=2;
                q=p.yz-vec2(.135,-.025);
            }
        }else if(p.y>1.3&&p.y<1.9&&p.x>0.){
            plate=6;
            q=p.yz-vec2(1.552,.297);
        }else if(p.y>1.92&&p.y<2.42){
            plate=7;
            rightHalf=true;
            q=p.yz-vec2(2.124,.137);
            tint=red;
        }else if(p.x<0.&&p.y< -2.665&&p.y> -3.32){
            plate=6;
            rightHalf=true;
            q=p.yz-vec2(-2.976,-.263);
        }else return;
    }else if(material==WING){
        bool top=details.w==0.?localN.z>0.:details.w>0.;
        dx=dpdx.xy;
        dy=dpdy.xy;
        if(x<2.65){
            // Match the variance of each projected pixel axis.
            if(top)wingWalk(base,rough,vec2(x,p.y),sqrt(dx*dx+dy*dy));
            if(x>2.&&top){
                if(x>2.353){
                    q=p.yx-vec2(.049,side*2.445);
                    dx=dx.yx;
                    dy=dy.yx;
                    scale=vec2(.5*side,-.5*side);
                    rightHalf=true;
                    plate=3;
                }else{
                    q=p.xy-vec2(2.173*side,-.14);
                    scale=vec2(.5);
                    plate=5;
                }
            }else{
                // Secondary identification on the wing nose faces forward.
                if(abs(x-1.40)>.20||details.x>.085)return;
                // Leading z and slope from wingSection(1.40), within .12 mm
                // over the plate. The same gradient drives the filter.
                q=vec2(1.40*side-p.x,p.z+.490386+.053205*(x-1.40));
                dx=vec2(-dpdx.x,dpdx.z+.053205*side*dpdx.x);
                dy=vec2(-dpdy.x,dpdy.z+.053205*side*dpdy.x);
                base=mix(base,black,stencilBox(q,vec2(.120,.049),pixel.xz));
                scale=vec2(.405,.50);
                tint=white;
                plate=7;
            }
        }else if(top){
            q=vec2(p.x-4.424*side,p.y-.449);
            scale=vec2(.60);
            rightHalf=true;
            plate=5;
        }else{
            // Three underside support points on each outer panel.
            if(x<5.85)return;
            if(p.y>.27){
                q=vec2(p.x-6.055*side,p.y-.498);
                scale.y=-1.;
            }else if(p.y<-.06){
                q=vec2(p.x-6.055*side,p.y+.181);
                scale.y=-1.;
            }else{
                q=vec2(p.y-.140,p.x-6.305*side);
                dx=dx.yx;
                dy=dy.yx;
            }
            scale*=.60;
            plate=3;
        }
    }else if(material==TAIL&&localN.z<0.){
        dx=dpdx.xy;
        dy=dpdy.xy;
        q=vec2(p.x-side*(x<1.8?1.43:2.627),p.y+6.183);
        scale=vec2(.60,-.60);
        plate=3;
    }else return;

    // R/G share the entire tile. B/A have four independent rows. The
    // last B row and three A rows each have two short inscriptions.
    bool warning=plate==8;
    bool split=plate==3||(plate>=5&&!warning);
    vec2 extent=warning?vec2(.5):vec2(split?.25:.5,.125);
    vec2 centre=warning?vec2(.5):vec2(split?(rightHalf?.75:.25):.5,.125+.25*float(plate&3));
    q*=scale*(1./.320);
    if(any(greaterThan(abs(q),extent)))return;
    vec4 masks=stencilFilter(q,dx*scale*1600.,dy*scale*1600.,centre,extent);
    if(warning){
        base=base*(1.-masks.r-masks.g)+red*masks.r+white*masks.g;
    }else{
        base=mix(base,tint,plate<4?masks.b:masks.a);
    }
}
