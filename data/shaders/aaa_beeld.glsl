/* Contactschaduw en mist in het HDR-beeld, voor de bloom.
 * a: 0 = plat beeld (blijft precies zoals het is), 0,5 = lucht, 1 = 3D of licht. */
uniform float u_ao; uniform vec3 u_fog;
vec3 dec(vec3 y){ vec3 t=clamp((y-0.75)*4.0,0.0,0.92); return min(y,vec3(0.75))+0.6*t/(1.0-t); }
void main(){
  vec3 c=texture(u_src,v_uv).rgb; float z=texture(u_depth,v_uv).r;
  if(z<-0.5){ o=vec4(c,0.0); return; }
  c=dec(c);
  if(z>0.5 && u_ao>0.0){
    /* Van halve grootte naar vol: de vier buren die op dezelfde afstand liggen. */
    vec2 n=vec2(textureSize(u_ao_tex,0)), f=v_uv*n-0.5; ivec2 b=ivec2(floor(f)); vec2 k=fract(f); float s=0.0,w=0.0;
    for(int i=0;i<4;i++){ ivec2 e=ivec2(i&1,i>>1); vec2 a=texelFetch(u_ao_tex,clamp(b+e,ivec2(0),ivec2(n)-1),0).rg;
      float q=(e.x==1?k.x:1.0-k.x)*(e.y==1?k.y:1.0-k.y)+0.02; q/=1.0+abs(a.g-z)/(z*0.01+2.0)*8.0; s+=a.r*q; w+=q; }
    float ao=s/w, l=max(c.r,max(c.g,c.b));
    ao=mix(1.0,ao*ao*(1.6-0.6*ao),u_ao);
    c*=mix(ao,1.0,smoothstep(0.95,1.6,l));              /* lampen blijven fel */
  }
  if(z>0.5 && u_fog.x>0.0){
    vec4 m=texture(u_mist,v_uv); float d=max(z-u_fog.y,0.0)/u_fog.z;
    float f=(1.0-exp(-pow(d,1.3)))*u_fog.x*m.a;
    c=mix(c,dec(m.rgb),f);
  }
  o=vec4(c,(z>0.5 || texture(u_mask,v_uv).r>0.5)?1.0:0.5);
}
