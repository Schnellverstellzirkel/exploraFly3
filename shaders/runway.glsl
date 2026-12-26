// Coordinates are metres across and along the paved surface. The two
// columns of J are the derivatives of the ground intersection, in m/px.
// Integrate parallel edge pairs together so even a subpixel line fades
// to its projected coverage instead of growing a pixel-wide fringe.
float band(float x,float width,float filterWidth){
    float s=max(.00001,filterWidth);
    return clamp((.5*(s+width)-abs(x))/s,0.,min(1.,width/s));
}

float interval(float x,float a,float b,float w){
    return band(x-.5*(a+b),b-a,w);
}

float chevron(vec2 p,mat2 J,vec2 span){
    // Offset from the outer edges of the V, perpendicular to each stroke.
    vec2 n=vec2(p.x<0.?-1.:1.,-.189);
    float diagonal=length(n*J);
    return band(dot(n,p)+.465,.93,diagonal)*interval(p.y,0.,12.19,span.y);
}

float paint(vec2 p,mat2 J,vec2 span){
    float x=abs(p.x),y=p.y;
    if(y<216.){
        float mark=interval(y,209.55,212.60,span.y);
        if(y>190.){
            float arm=x-(x<7.62?3.81:11.43);
            return max(mark,chevron(vec2(arm,206.62-y),mat2(J[0]*vec2(p.x<0.?-1.:1.,-1.),J[1]*vec2(p.x<0.?-1.:1.,-1.)),span));
        }
        float d=mod(186.84-y+10.,60.96)-10.;
        float tail=band(x,.457,span.x)*interval(d,11.88,35.62,span.y);
        return max(mark,max(tail,chevron(vec2(p.x,d),mat2(J[0]*vec2(1,-1),J[1]*vec2(1,-1)),span)));
    }
    if(y<271.){
        float nearest=2.62+clamp(round((x-2.62)/3.50),0.,3.)*3.50;
        return interval(y,218.65,264.38,span.y)*band(x-nearest,1.75,span.x);
    }
    if(y<303.){
        float column=band(p.x+4.57,2.44,span.x)*interval(y,276.8,295.1,span.y);
        float horizontal=interval(p.x,.60,6.70,span.x)*
           max(interval(y,276.8,279.84,span.y),max(interval(y,284.72,287.16,span.y),
                                                    interval(y,292.06,295.1,span.y)));
        float vertical=band(p.x-(y<285.9?1.82:5.48),2.44,span.x)*
                       interval(y,278.,294.,span.y);
        return max(column,max(horizontal,vertical));
    }
    float dash=band(x,.457,span.x)*interval(mod(y-306.+12.,60.96),12.,48.576,span.y);
    return max(dash,band(x-8.99,6.10,span.x)*interval(y,523.5,569.2,span.y));
}

float runwayCoverage(vec2 p,vec2 span){
    return band(p.x,30.48,span.x)*interval(p.y,0.,1830.,span.y);
}
