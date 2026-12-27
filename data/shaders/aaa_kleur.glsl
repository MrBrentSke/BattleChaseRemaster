/* Kleurfilters en de achtergrond van de wireframe. Laatste stap, na al het licht.
 * u_fx: welk filter, sterkte, wireframe, race. u_car / u_eng: plek van auto's en hun
 * motor vanuit de camera (w = telt mee). */
float hash(vec2 p){ p=fract(p*vec2(0.1031,0.1030)); p+=dot(p,p.yx+33.33); return fract((p.x+p.y)*p.x); }
float lum(vec3 c){ return dot(c,vec3(0.2126,0.7152,0.0722)); }
float noise(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
  return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x),f.y); }
float T(){ return mod(u_time,600.0); }
/* 1/afstand loopt recht over elk vlak: waar dat knikt zit een rand. */
float inv(vec2 uv){ float z=texture(u_depth,uv).r; return z>0.5 ? 1.0/z : 0.0; }
float edges(vec2 uv,float r){
  vec2 d=r*u_rcp; float c=inv(uv), l=inv(uv-vec2(d.x,0)), q=inv(uv+vec2(d.x,0)), b=inv(uv-vec2(0,d.y)), t=inv(uv+vec2(0,d.y));
  float m=max(max(max(l,q),max(b,t)),max(c,1e-6));
  return smoothstep(0.010,0.05,(abs(l+q-2.0*c)+abs(b+t-2.0*c))/m);
}
vec3 view(vec2 uv,float z){ return vec3((uv.x-u_proj.y)*u_proj.w,u_proj.z-uv.y,1.0/u_proj.x)*u_proj.x*z; }
vec2 project(vec3 p){ return vec2(p.x/(p.z*u_proj.x*u_proj.w)+u_proj.y,u_proj.z-p.y/(p.z*u_proj.x)); }
bool main_view(){ return all(greaterThan(v_uv,u_view.xy)) && all(lessThan(v_uv,u_view.zw)); }
/* e.w = sinus van de camerahoek: zo weten we wat boven de weg uitsteekt. */
float car(vec4 c,vec4 e,vec3 P){ if(c.w<0.05) return 0.0;
  vec3 d=P-c.xyz; float up=dot(d,vec3(0.0,-sqrt(max(1.0-e.w*e.w,0.0)),-e.w))/c.w, r=length(d)/c.w;
  return smoothstep(-53.0,-43.0,up)*max(0.60*smoothstep(150.0,112.0,r), 0.62+0.45*smoothstep(95.0,30.0,length(P-e.xyz)/c.w)-step(95.0,length(P-e.xyz)/c.w)); }
float heat(vec3 P){ return max(car(u_car0,u_eng0,P),max(car(u_car1,u_eng1,P),car(u_car2,u_eng2,P))); }
vec3 iron(float t){ t=clamp(t,0.0,1.0);
  vec3 a=mix(vec3(0.01,0.0,0.09),vec3(0.22,0.02,0.50),smoothstep(0.0,0.25,t)); a=mix(a,vec3(0.78,0.08,0.42),smoothstep(0.22,0.48,t));
  a=mix(a,vec3(1.0,0.42,0.05),smoothstep(0.45,0.68,t)); a=mix(a,vec3(1.0,0.85,0.15),smoothstep(0.66,0.86,t)); return mix(a,vec3(1.0,1.0,0.92),smoothstep(0.85,1.0,t)); }
float brackets(vec4 c){ if(c.w<0.05 || c.z<60.0) return 0.0;
  vec2 m=project(c.xyz), r=vec2(105.0*c.w/(c.z*u_proj.x*u_proj.w),85.0*c.w/(c.z*u_proj.x)), q=abs(v_uv-m)/max(r,vec2(0.012,0.02));
  vec2 w=vec2(2.2)*u_rcp/max(r,vec2(0.012,0.02)); float k=max(q.x,q.y); bool rim=k<1.0 && (q.x>1.0-w.x || q.y>1.0-w.y);
  return rim && min(q.x,q.y)>0.55 ? 1.0 : 0.0; }
void main(){
  vec4 s=texture(u_src,v_uv); vec3 c=s.rgb, base=c; int fx=int(u_fx.x+0.5); bool race=u_fx.w>0.5;
  float z=texture(u_depth,v_uv).r; bool flat2d=race && z<-0.5, air=race && abs(z)<=0.5, solid=z>0.5, big=main_view();
  vec2 px=v_uv*u_size, q=v_uv-0.5; float h=u_size.y/1080.0, t=T(), l=lum(c);
  if(u_fx.z>0.5 && u_fx.z<1.5 && air) c=mix(vec3(0.004,0.010,0.030),vec3(0.03,0.02,0.10),smoothstep(0.5,1.0,v_uv.y));
  if(u_fx.z>0.5) base=c;
  l=lum(c);
  if(fx==1){                                              /* Night Vision */
    float g=pow(l*1.5+0.02,0.72); if(solid && big) g+=0.30*heat(view(v_uv,z))*(0.6+0.4*l);
    g+= (hash(floor(px/(1.6*h))+floor(t*24.0)*17.0)-0.5)*0.16; g*=0.93+0.07*sin(px.y/h*2.1);
    if(air) g*=0.55;
    c=vec3(0.10,1.0,0.28)*g+vec3(0.55,0.25,0.50)*smoothstep(0.75,1.3,g);
    vec2 e=q*vec2(u_size.x/u_size.y,1.0); c*=1.0-smoothstep(0.42,0.86,length(e*vec2(0.62,1.0)));
    if(flat2d) c=max(c,vec3(0.10,1.0,0.28)*lum(base)*0.85);
  } else if(fx==2){                                       /* Thermal */
    if(!flat2d || !race){ float w=air ? 0.03 : 0.15+0.20*l;
      if(solid){ w+=0.07*exp(-z/2600.0); if(big) w=max(w*0.8,heat(view(v_uv,z))*(0.98+0.26*l)); }
      w=max(w,0.95*smoothstep(0.80,1.0,l)*smoothstep(0.05,0.35,base.r-base.b));   /* vlammen en lampen */
      w+=(hash(floor(px/(3.0*h))+floor(t*12.0)*7.0)-0.5)*0.03; c=iron(w); }
  } else if(fx==3){                                       /* Robot Vision */
    float e=solid||air ? edges(v_uv,1.3*h) : 0.0;
    c=vec3(1.0,0.10,0.05)*(pow(l,0.85)*0.95+0.05)+vec3(1.0,0.55,0.35)*e*0.35;
    c*=0.86+0.14*sin(px.y/h*1.57); c+=vec3(0.35,0.02,0.0)*smoothstep(0.04,0.0,abs(fract(v_uv.y+t*0.12)-0.5));
    if(big){ float k=max(brackets(u_car1),brackets(u_car2)); c=mix(c,vec3(1.0,0.95,0.85),k*(0.65+0.35*sin(t*7.0))); }
    c*=1.0-0.75*smoothstep(0.30,0.80,dot(q,q)*1.7); if(flat2d) c=vec3(1.0,0.22,0.14)*lum(base)*1.25;
  } else if(fx==4){                                       /* Neon Edges */
    if(solid||air){ float e=edges(v_uv,1.6*h), f=edges(v_uv,4.0*h);
      vec3 k=0.5+0.5*cos(6.2832*(vec3(0.0,0.33,0.67)+(solid?z/5200.0:0.0)-t*0.07)); k=mix(k,vec3(1.0),0.12);
      c=c*0.07+vec3(0.0,0.004,0.02)+k*(e*1.0+f*0.28); if(air) c*=0.8; }
  } else if(fx==5){                                       /* Comic Book */
    vec3 k=c*1.02; float m=max(k.r,max(k.g,k.b)); float st=floor(m*5.0+0.5)/5.0; k*= m>0.001 ? st/m : 1.0; k=mix(vec3(lum(k)),k,1.45);
    vec2 d=mat2(0.707,-0.707,0.707,0.707)*px/(7.0*h); float r=length(fract(d)-0.5); if(!flat2d) k*=mix(0.72,1.0,smoothstep(0.0,0.10,r-0.52*clamp(0.62-l,0.0,1.0)));
    float e=solid||air ? edges(v_uv,1.8*h) : 0.0; c=mix(clamp(k,0.0,1.0),vec3(0.02,0.02,0.04),e);
  } else if(fx==6){                                       /* Old Movie */
    float f=floor(t*18.0); vec2 u=v_uv+vec2(0.0,(hash(vec2(f,3.0))-0.5)*0.004); l=lum(texture(u_src,u).rgb);
    l=pow(l,1.15)*1.12*(0.95+0.07*hash(vec2(f,9.0))); l+=(hash(floor(px/(1.5*h))+f*13.0)-0.5)*0.13;
    for(int i=0;i<2;i++){ float x=hash(vec2(floor(f/5.0),float(i)+20.0)); l+=0.22*smoothstep(0.0011,0.0,abs(v_uv.x-x-0.002*sin(v_uv.y*9.0)))*step(0.45,hash(vec2(floor(f/5.0),float(i)+40.0))); }
    float b=noise(v_uv*vec2(34.0,20.0)+f*5.17); l*=1.0-0.75*smoothstep(0.955,0.985,b);
    c=l*vec3(1.06,0.93,0.72); c*=1.0-0.85*smoothstep(0.28,0.85,dot(q,q)*1.9);
  } else if(fx==7){                                       /* Handheld */
    vec2 cell=vec2(5.0*h); vec2 g=(floor(px/cell)+0.5)*cell; l=lum(texture(u_src,g*u_rcp).rgb); ivec2 i=ivec2(mod(floor(px/cell),4.0));
    const int B[16]=int[16](0,8,2,10,12,4,14,6,3,11,1,9,15,7,13,5); l=pow(l,0.9)*1.1+(float(B[i.y*4+i.x])/16.0-0.47)*0.26;
    float n=clamp(floor(l*4.0),0.0,3.0); c=n<0.5?vec3(0.10,0.18,0.10):n<1.5?vec3(0.25,0.40,0.20):n<2.5?vec3(0.50,0.62,0.18):vec3(0.72,0.78,0.30);
    vec2 r=fract(px/cell); c*=1.0-0.13*step(0.80,max(r.x,r.y));
  } else if(fx==8){                                       /* VHS */
    float y=floor(px.y/(2.0*h)), f=floor(t*25.0); float roll=fract(-t*0.07), band=smoothstep(0.06,0.0,abs(v_uv.y-roll));
    float sh=(hash(vec2(y,f))-0.5)*0.0016+band*(hash(vec2(y,f+3.0))-0.5)*0.030+0.0012*sin(v_uv.y*42.0+t*3.0); if(v_uv.y<0.03) sh+=0.02*(hash(vec2(y,f+9.0))-0.2);
    vec2 u=vec2(v_uv.x+sh,v_uv.y); float w=0.0028; vec3 a=texture(u_src,u).rgb, r=texture(u_src,u+vec2(w,0)).rgb, b=texture(u_src,u-vec2(w*1.4,0)).rgb;
    vec3 k=(r+a+b)/3.0; c=vec3(lum(a))+(vec3(r.r,k.g,b.b)-lum(k))*1.18; c=c*0.90+0.045; c+=(hash(px/(1.5*h)+f)-0.5)*0.075+band*0.10*hash(vec2(floor(px.x/(9.0*h)),y+f));
    c*=0.95+0.05*sin(px.y/h*3.14159);
  } else if(fx==9){                                       /* CRT */
    vec2 e=q*2.0; e*=1.0+vec2(0.030,0.045)*e.yx*e.yx; vec2 u=e*0.5+0.5;
    if(any(lessThan(u,vec2(0.0)))||any(greaterThan(u,vec2(1.0)))) c=vec3(0.0); else {
      vec3 k=texture(u_src,u).rgb; k=k*k; float line=u.y*240.0, d=abs(fract(line)-0.5)*2.0; float m=mix(1.15,0.42,d*d*(1.0-0.55*lum(k)));
      float p=mod(floor(px.x/max(h,1.0)),3.0); vec3 mask=p<0.5?vec3(1.22,0.84,0.84):p<1.5?vec3(0.84,1.22,0.84):vec3(0.84,0.84,1.22);
      c=sqrt(clamp(k*m*mask*1.32,0.0,1.0)); c*=1.0-0.50*smoothstep(0.35,1.0,dot(e,e)*0.55); }
  } else if(fx==10){                                      /* Sonar */
    if(solid||air){ float e=edges(v_uv,1.5*h), ring=fract(t*0.38)*9000.0, d=solid?z:99999.0, b=ring-d;
      float wave=b>0.0 ? exp(-b/520.0) : 0.0, rest=solid ? 0.10+0.75*exp(-max(b,0.0)/3800.0)*step(0.0,b) : 0.0;
      c=vec3(0.0,0.010,0.022)+vec3(0.10,0.80,1.0)*(e*rest+wave*(0.16+0.5*l)+0.7*exp(-abs(b)/55.0)*step(0.0,b+55.0));
      if(solid && big) c+=vec3(1.0,0.25,0.15)*max(car(u_car1,u_eng1,view(v_uv,z)),car(u_car2,u_eng2,view(v_uv,z)))*(0.25+0.6*wave); }
  } else if(fx==11){                                      /* Dream */
    vec2 u=flat2d?v_uv:v_uv+0.006*vec2(sin(v_uv.y*13.0+t*1.1),cos(v_uv.x*11.0+t*0.9)); vec3 k=texture(u_src,u).rgb;
    if(!flat2d){ vec3 b=vec3(0.0); for(int i=0;i<8;i++){ float a=float(i)*0.7854; b+=texture(u_src,u+vec2(cos(a),sin(a))*vec2(u_size.y/u_size.x,1.0)*0.010).rgb; } k=1.0-(1.0-k*0.88)*(1.0-b/8.0*0.45);
      float a=0.9*sin(t*0.35+(solid?z/6000.0:0.6)), ca=cos(a), sa=sin(a); vec3 ax=vec3(0.57735); k=k*ca+cross(ax,k)*sa+ax*dot(ax,k)*(1.0-ca); k=mix(vec3(lum(k)),k,1.30); }
    c=k;
  }
  o=vec4(clamp(mix(base,c,fx>0?u_fx.y:0.0),0.0,1.0),1.0);
}
