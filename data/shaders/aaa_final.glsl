uniform float u_bloom; uniform float u_grade;
vec3 enc(vec3 x){ vec3 d=max(x-0.75,0.0); return min(x,vec3(0.75))+0.25*d/(d+0.6); }
vec3 dec(vec3 y){ vec3 t=clamp((y-0.75)*4.0,0.0,0.92); return min(y,vec3(0.75))+0.6*t/(1.0-t); }
void main(){
  vec3 c=texture(u_src,v_uv).rgb;
  float m=texture(u_mask,v_uv).r;
  vec3 glow=texture(u_glow,v_uv).rgb*0.50+texture(u_near,v_uv).rgb*0.22;
  /* De gloed valt ook over lucht en rand; letters en tellers blijven leesbaar. */
  vec3 hdr=dec(c)+glow*u_bloom*mix(0.55,1.0,m);
  vec3 lit=dot(glow,vec3(1.0))*u_bloom>0.001 || m>0.5 ? enc(hdr) : c;
  /* Filmische kleuren, alleen op het 3D-beeld. */
  float l=dot(lit,vec3(0.2126,0.7152,0.0722));
  vec3 g=mix(vec3(l),lit,1.0+0.22*u_grade);
  g=mix(g,g*g*(3.0-2.0*g),0.30*u_grade);
  g*=mix(vec3(1.0),mix(vec3(0.94,0.98,1.07),vec3(1.05,1.01,0.94),smoothstep(0.1,0.8,l)),u_grade);
  vec2 q=v_uv-0.5;
  g*=1.0-0.35*u_grade*smoothstep(0.25,0.75,dot(q,q)*1.6);
  o=vec4(mix(lit,clamp(g,0.0,1.0),m),1.0);
}
