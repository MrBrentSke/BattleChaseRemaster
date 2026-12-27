void main(){
  vec2 s=1.0/vec2(textureSize(u_src,0));
  vec3 c=texture(u_src,v_uv).rgb*4.0;
  c+=texture(u_src,v_uv+s*vec2(-1.0,-1.0)).rgb+texture(u_src,v_uv+s*vec2(1.0,-1.0)).rgb;
  c+=texture(u_src,v_uv+s*vec2(-1.0, 1.0)).rgb+texture(u_src,v_uv+s*vec2(1.0, 1.0)).rgb;
  o=vec4(c/8.0,1.0);
}
