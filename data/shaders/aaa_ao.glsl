uniform float u_ao;
/* Maten in de wereld van het spel: een kart is ongeveer 200 breed. */
vec3 pos(vec2 uv,float z){ return vec3((uv.x-u_proj.y)*u_proj.w,uv.y-u_proj.z,1.0/u_proj.x)*u_proj.x*z; }
float zat(vec2 uv){ return texelFetch(u_depth,ivec2(uv*vec2(textureSize(u_depth,0))),0).r; }
vec3 side(vec2 uv,vec3 P,vec2 d){
  float a=zat(uv+d), b=zat(uv-d);
  vec3 A=a>0.5?pos(uv+d,a)-P:vec3(0.0,0.0,1e6), B=b>0.5?P-pos(uv-d,b):vec3(0.0,0.0,1e6);
  return abs(A.z)<abs(B.z)?A:B;
}
void main(){
  vec2 ds=vec2(textureSize(u_depth,0)), uv=(floor(v_uv*ds)+0.5)/ds; float z=zat(uv);
  if(u_ao<=0.0 || z<=0.5){ o=vec4(1.0,max(z,0.0),0.0,1.0); return; }
  vec3 P=pos(uv,z), dx=side(uv,P,vec2(u_rcp.x,0.0)), dy=side(uv,P,vec2(0.0,u_rcp.y));
  vec3 N=cross(dx,dy); float nl=length(N);
  if(nl<1e-9 || abs(dx.z)>9e5 || abs(dy.z)>9e5){ o=vec4(1.0,z,0.0,1.0); return; }
  N/=nl; if(dot(N,P)>0.0) N=-N;
  float R=110.0+0.014*z, r=min(R/(z*u_proj.x),0.13);
  float noise=fract(52.9829189*fract(dot(floor(gl_FragCoord.xy),vec2(0.06711056,0.00583715))));
  float occ=0.0, bias=1.5+0.0025*z;
  for(int i=0;i<9;i++){
    float t=(float(i)+noise)/9.0, an=(float(i)*2.399963+noise*6.2831853);
    vec2 q=uv+vec2(cos(an)/u_proj.w,sin(an))*r*(0.04+0.96*t*t);
    if(q.x<0.0||q.y<0.0||q.x>=1.0||q.y>=1.0) continue;
    float s=zat(q); if(s<=0.5) continue;
    vec3 v=pos(q,s)-P; float d2=dot(v,v);
    occ+=max(dot(v,N)-bias,0.0)/(sqrt(d2)+1.0)*max(1.0-d2/(R*R*2.2),0.0);
  }
  o=vec4(clamp(1.0-occ*(2.6/9.0),0.0,1.0),z,0.0,1.0);
}
