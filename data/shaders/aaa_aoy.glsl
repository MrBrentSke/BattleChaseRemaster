/* Ruis wegvegen zonder over randen heen te gaan. */
void main(){
  ivec2 p=ivec2(gl_FragCoord.xy), n=textureSize(u_in,0)-1; vec2 c=texelFetch(u_in,p,0).rg; float s=c.r*1.0, w=1.0;
  if(c.g>0.5) for(int i=-3;i<=3;i++){ if(i==0) continue;
    vec2 q=texelFetch(u_in,clamp(p+ivec2(0,i),ivec2(0),n),0).rg;
    float k=exp(-float(i*i)*0.11)*max(1.0-abs(q.g-c.g)/(c.g*0.035+10.0),0.0); s+=q.r*k; w+=k; }
  o=vec4(s/w,c.g,0.0,1.0);
}
