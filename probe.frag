#version 450
layout(push_constant) uniform Pattern { uint frame; } pc;
layout(location=0) out vec4 color;
void main(){
    uvec2 xy=uvec2(gl_FragCoord.xy);
    uint k=pc.frame;
    uvec3 rgb=uvec3(xy.x+17u*k,xy.y+31u*k,(xy.x^xy.y)+13u*k)&255u;
    color=vec4(vec3(rgb)/255.0,1.0);
}
