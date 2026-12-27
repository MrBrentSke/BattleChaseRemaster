/* Kleur van de mist: de lucht die op het scherm het dichtst bij is. Zonder
 * lucht in beeld (tunnel) blijft de laatste kleur staan en trekt de mist weg. */
void main(){
  ivec2 n=textureSize(u_sky,0); vec4 s=vec4(0.0); float all=0.0;
  for(int y=0;y<n.y;y+=2) for(int x=0;x<n.x;x+=3){
    vec4 c=texelFetch(u_sky,ivec2(x,y),0);
    vec2 d=(vec2(float(x),float(y))+0.5)/vec2(n)-v_uv; d*=d;
    s+=c*(exp(-d.x*14.0-d.y*40.0)+0.002); all+=c.a;
  }
  vec4 old=texture(u_old,v_uv);
  vec3 c=s.a>1e-5 ? s.rgb/s.a : old.rgb;
  float a=smoothstep(0.0,1.0,all*6.0/float(n.x*n.y)*25.0);
  bool first=dot(old.rgb,vec3(1.0))+old.a<=0.0;
  o=first ? vec4(c,a) : vec4(mix(old.rgb,c,s.a>1e-5?0.12:0.0),mix(old.a,a,0.06));
}
