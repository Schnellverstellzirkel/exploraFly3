#version 460
layout(location=0) in vec3 localPos;
layout(location=1) flat in int row;
layout(location=0) out vec4 color;
layout(location=2) in vec3 normal;
layout(location=3) flat in float diagnostic;
void main(){
    color=vec4(row==1?1.:0.,row==2?1.:0.,step(1.884,length(localPos.xz)),row>0?1.:-17.);
    if(row>0&&diagnostic>0.)color.rgb=.5+.5*normalize(normal);
    if(diagnostic<0.)color.rgb=vec3(1.);
}
