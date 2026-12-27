uniform float u_threshold;
void main(){
  vec3 sum=vec3(0.0); float w=0.0;
  /* Vier punten, gewogen op helderheid: losse felle pixels flikkeren dan niet. */
  for(int i=0;i<4;i++){
    vec2 p=v_uv+u_rcp*(vec2(float(i&1),float(i>>1))-0.5);
    vec4 q=texture(u_src,p); vec3 c=q.rgb*clamp(q.a*2.0-1.0,0.0,1.0);
    float l=max(c.r,max(c.g,c.b)), k=1.0/(1.0+l);
    float soft=clamp(l-u_threshold+0.15,0.0,0.3); soft=soft*soft/0.6;
    sum+=c*(max(soft,l-u_threshold)/max(l,1e-4))*k; w+=k;
  }
  o=vec4(sum/w,1.0);
}
