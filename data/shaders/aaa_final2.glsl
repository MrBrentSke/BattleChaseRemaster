uniform float u_bloom; uniform float u_grade; uniform vec3 u_blur; uniform vec4 u_view;
vec3 enc(vec3 x){ vec3 d=max(x-0.75,0.0); return min(x,vec3(0.75))+0.25*d/(d+0.6); }
vec3 dec(vec3 y){ vec3 t=clamp((y-0.75)*4.0,0.0,0.92); return min(y,vec3(0.75))+0.6*t/(1.0-t); }
void main(){
  vec4 s=texture(u_src,v_uv); vec3 c=s.rgb; float m=step(0.75,s.a); bool flat2d=s.a<0.25;
  /* Vervaging naar buiten toe, alleen in het grote beeld en nooit over de tellers. */
  if(u_blur.x>0.0 && !flat2d && all(greaterThan(v_uv,u_view.xy)) && all(lessThan(v_uv,u_view.zw))){
    vec2 d=v_uv-u_blur.yz, e=d/(u_view.zw-u_view.xy)*2.0;
    float k=smoothstep(0.45,1.45,length(e))*u_blur.x*0.11;
    if(k>0.0005){
      float n=fract(52.9829189*fract(dot(gl_FragCoord.xy,vec2(0.06711056,0.00583715)))), w=1.0;
      for(int i=0;i<7;i++){
        vec2 p=clamp(v_uv-d*k*(float(i)+n)/7.0,u_view.xy+u_rcp,u_view.zw-u_rcp);
        vec4 q=texture(u_src,p); float g=smoothstep(0.2,0.45,q.a); c+=q.rgb*g; w+=g;
      }
      c/=w;
    }
  }
  vec3 glow=texture(u_glow,v_uv).rgb*0.50+texture(u_near,v_uv).rgb*0.22;
  /* De gloed valt ook over lucht en rand; letters en tellers blijven leesbaar. */
  vec3 add=glow*u_bloom*mix(0.55,1.0,m);
  vec3 lit=!flat2d ? enc(c+add) : dot(add,vec3(1.0))>0.001 ? enc(dec(c)+add) : c;
  float l=dot(lit,vec3(0.2126,0.7152,0.0722));
  vec3 g=mix(vec3(l),lit,1.0+0.22*u_grade);
  g=mix(g,g*g*(3.0-2.0*g),0.30*u_grade);
  g*=mix(vec3(1.0),mix(vec3(0.94,0.98,1.07),vec3(1.05,1.01,0.94),smoothstep(0.1,0.8,l)),u_grade);
  vec2 q=v_uv-0.5;
  g*=1.0-0.35*u_grade*smoothstep(0.25,0.75,dot(q,q)*1.6);
  o=vec4(mix(lit,clamp(g,0.0,1.0),m),1.0);
}
