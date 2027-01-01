#ifndef FLY_GUIDANCE_GLSL
#define FLY_GUIDANCE_GLSL

// Local sign strokes in units of one legend height. The shaft and
// chevron face right for traffic leaving Runway 30.
float penLine(vec2 p,vec2 start,vec2 end){
    vec2 d=end-start;
    p-=start;
    return length(p-d*clamp(dot(p,d)/dot(d,d),0.,1.));
}

float taxiLetter(vec2 p,bool alpha){
    if(alpha){
        p.x=abs(p.x);
        float side=penLine(p,vec2(.31,-.43),vec2(.014,.43));
        return min(side,penLine(p,vec2(0.,-.13),vec2(.205,-.13)));
    }
    float post=penLine(p,vec2(-.24,-.43),vec2(-.24,.43));
    float bar=penLine(p,vec2(-.24,.43),vec2(.26,.43));
    return min(post,min(bar,penLine(p,vec2(-.24,.03),vec2(.15,.03))));
}

float holdNumber(vec2 p){
    float c=clamp(round(p.x/.94),-2.,2.);
    p.x-=c*.94;
    if(c<=-2.){ // 1
        float stem=penLine(p,vec2(.035,-.43),vec2(.035,.43));
        return min(stem,penLine(p,vec2(.035,.43),vec2(-.16,.29)));
    }
    if(c==-1.){ // 2
        vec2 q=p-vec2(0.,.17);
        float arc=abs(length(q)-.26);
        float stroke=penLine(p,vec2(.191,-.006),vec2(-.27,-.43));
        float base=penLine(p,vec2(-.27,-.43),vec2(.27,-.43));
        return min(min(stroke,base),q.y>=min(0.,-q.x)?arc:1.);
    }
    if(c==0.)return penLine(p,vec2(-.19,0.),vec2(.19,0.));
    if(c==1.){ // 3
        p.y=abs(p.y);
        vec2 q=p-vec2(.045,.215);
        return q.y>=0.||q.x>=0.?abs(length(q)-.215):min(length(q+vec2(.215,0.)),length(p-vec2(.045,0.)));
    }
    return abs(penLine(p,vec2(0.,-.17),vec2(0.,.17))-.26);
}

vec3 guidanceFace(vec2 uv,vec2 foot,float width,bool alpha){
    vec2 p=(uv-vec2(.5*width,.2286))/.3048;
    float span=max(.001,max(foot.x,foot.y)/.3048);
    vec3 yellow=vec3(.74,.401,.026);
    vec3 black=vec3(.022,.021,.018);
    vec3 base=yellow,ink=black;
    float stroke;
    if(width<1.){
        float letter=taxiLetter(p+vec2(.67,0.),alpha);
        p.y=abs(p.y);
        float arrow=min(penLine(p,vec2(.18,0.),vec2(1.11,0.)),
                        penLine(p,vec2(.82,.31),vec2(1.13,0.)));
        stroke=min(arrow,letter);
    }else if(p.x< -1.6){
        base=black;
        ink=yellow;
        p.x+=2.55;
        float rim=max(abs(p.x)-.82,abs(p.y)-.62);
        stroke=min(taxiLetter(p,alpha),abs(rim)+.042);
    }else{
        base=vec3(.58,.018,.012);
        ink=vec3(.78,.765,.71);
        stroke=holdNumber(p-vec2(.95,0.));
    }
    // As the glyphs become unresolved, retain their mean ink area.
    float cover=clamp(.5+(.071-stroke)/span,0.,1.);
    return mix(base,ink,mix(cover,.19,smoothstep(.15,.58,span)));
}
#endif
