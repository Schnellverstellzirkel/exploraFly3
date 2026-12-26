// Close print is a procedural engraving of the very same stamps used to
// generate area mips. The face atlas stores only the overlapping strokes
// of one 1/8-radius bin in the two free channels of the last ninety-six rows.
int commandOffset(int i) {
    vec2 bytes=texelFetch(scales,ivec2(i&1023,416+(i>>10)),0).ba;
    return int(dot(bytes,vec2(255.,65280.))+.5);
}
vec2 closeScale(int id,vec2 p,float pixel) {
    ivec2 cell=clamp(ivec2((p+1.)*8.),ivec2(0),ivec2(15));
    int k=(id<<8)+cell.x+16*cell.y;
    int first=commandOffset(k),last=commandOffset(k+1);
    vec2 ink=vec2(0.);
    for(int i=first;i<last;++i) {
        ivec2 a=ivec2(2*(i&511)+1,425+2*(i>>9));
        vec2 uv=vec2(a)*vec2(1./1024.,1./512.);
        vec4 b=textureGather(scales,uv,2),c=textureGather(scales,uv,3);
        uvec4 u=uvec4(b*255.+c*65280.+.5);
        uvec4 hi=u>>12;
        uint symbol=hi.x+((hi.y&7u)<<4);
        float weight=float(hi.z+(hi.w<<4));
        vec4 v=vec4(u&4095u);
        vec2 d=(p+1.)-v.xy/2048.;
        float angle=v.z*(circle/4096.);
        vec2 q=intoHand(angle)*d;
        float halfLength=v.w/8192.;
        float value=0.;
        if(symbol>1u) {
            vec2 chart=q/halfLength;
            if(all(lessThan(abs(chart),vec2(5.5,7.5)))) {
                if(symbol>=48u&&symbol<=57u) {
                    uint digit=symbol-48u;
                    vec2 address=vec2(704.+64.*float(digit%5u),320.)+4.*chart;
                    vec2 both=textureLod(scales,address*vec2(1./1024.,1./512.),0.).ba;
                    float dist=2.*(digit<5u?both.x:both.y);
                    value=clamp(.5+(weight/128.-dist)*(halfLength/pixel),0.,1.);
                } else value=letter(symbol,chart,pixel/halfLength,weight/128.);
            }
        } else if(symbol==1u) {
            float radius=weight/8192.;
            q.x=max(0.,abs(q.x)-max(0.,halfLength-radius));
            value=stripe(length(q),radius,pixel);
        } else {
            // A strip in the original text's rightward basis.
            float across=stripe(q.y,weight/8192.,pixel);
            value=across*stripe(q.x,halfLength,pixel);
        }
        if(hi.y<8u)ink.x=max(ink.x,value);
        else ink.y=max(ink.y,value);
    }
    return ink;
}
