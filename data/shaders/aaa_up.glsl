void main(){
  vec2 s=1.0/vec2(textureSize(u_low,0));
  vec3 c=vec3(0.0);
  for(int y=-1;y<=1;y++) for(int x=-1;x<=1;x++)
    c+=texture(u_low,v_uv+s*vec2(float(x),float(y))).rgb*float((2-abs(x))*(2-abs(y)));
  o=vec4(texture(u_high,v_uv).rgb+c/16.0*0.85,1.0);
}
