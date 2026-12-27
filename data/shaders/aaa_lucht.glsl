/* Gemiddelde kleur van de lucht per blokje. a = welk deel van het blokje lucht is. */
void main(){
  vec4 s=vec4(0.0);
  for(int y=0;y<4;y++) for(int x=0;x<4;x++){
    vec2 p=v_uv+u_rcp*((vec2(float(x),float(y))+0.5)/4.0-0.5);
    float z=texture(u_depth,p).r; vec3 c=texture(u_src,p).rgb;
    /* Zwarte balken zijn geen lucht. */
    float w=(z>-0.5 && z<0.5 && max(c.r,max(c.g,c.b))>0.02) ? 1.0 : 0.0;
    s+=vec4(c,1.0)*w;
  }
  o=vec4(s.rgb,s.a)/16.0;
}
