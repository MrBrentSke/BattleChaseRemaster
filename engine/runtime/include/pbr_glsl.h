/* pbr_glsl.h -- one physically based light model, shared by the game renderer
 * (gpu_gl_renderer.c) and the studio viewer of the debug menu. GLSL 330.
 *
 * All directions are in view space: x right, y DOWN, z away from the eye (the
 * GTE's own axes). Colours enter and leave in display gamma. */
#ifndef PSX_PBR_GLSL_H
#define PSX_PBR_GLSL_H

/* A bright value is stored in an 8 bit target with a soft shoulder: below 0.75
 * nothing changes, above it 0.75..1 carries 0.75..about 8. pbr_dec is the exact
 * inverse; the bloom chain (shaders/aaa.pfx) uses the same two constants. */
#define PBR_GLSL_RANGE \
    "vec3 pbr_enc(vec3 x){ vec3 d=max(x-0.75,0.0); return min(x,vec3(0.75))+0.25*d/(d+0.6); }\n" \
    "vec3 pbr_dec(vec3 y){ vec3 t=clamp((y-0.75)*4.0,0.0,0.92); return min(y,vec3(0.75))+0.6*t/(1.0-t); }\n"

#define PBR_GLSL \
    PBR_GLSL_RANGE \
    "uniform vec4 u_pb0;     /* on, emissive intensity, rim light, relief */\n" \
    "uniform vec4 u_pb1;     /* gloss, sun, ambient, reflections */\n" \
    "uniform vec3 u_pbL;     /* towards the sun */\n" \
    "uniform vec3 u_pbU;     /* up */\n" \
    "uniform vec3 u_pbSun; uniform vec3 u_pbSky; uniform vec3 u_pbHor; uniform vec3 u_pbGnd;\n" \
    "vec3 pbr_env(vec3 d, float rough){\n" \
    "  float t=dot(d,u_pbU), w=mix(0.06,0.75,rough);\n" \
    "  vec3 sky=mix(u_pbHor,u_pbSky,smoothstep(0.0,0.55+0.4*rough,t));\n" \
    "  return mix(u_pbGnd,sky,smoothstep(-w,w,t));\n" \
    "}\n" \
    "/* base: texture colour. m: normal.xy, roughness, metallic. e: emissive, occlusion.\n" \
    " * N, T: interpolated normal and tangent, sgn: handedness, ray: eye to surface. */\n" \
    "vec3 pbr_shade(vec3 base, vec4 m, vec4 e, vec3 N, vec3 T, float sgn, vec3 ray, float kart){\n" \
    "  vec3 V=-normalize(ray); N=normalize(N);\n" \
    "  if(dot(N,V)<0.0) N=normalize(N-1.02*dot(N,V)*V);\n" \
    "  T=T-N*dot(N,T); float tl=length(T);\n" \
    "  vec2 b=(m.xy*2.0-1.0)*u_pb0.w;\n" \
    "  vec3 n=N;\n" \
    "  if(tl>1e-4){ T/=tl; vec3 B=cross(N,T)*sgn; n=normalize(N+T*b.x+B*b.y); }\n" \
    "  float rough=clamp(m.z*(1.0-0.75*u_pb1.x),0.08,1.0), metal=m.w;\n" \
    "  vec3 alb=pow(max(base,vec3(0.0)),vec3(2.2));\n" \
    "  vec3 H=normalize(V+u_pbL+n*1e-3);\n" \
    "  float nl=max(dot(n,u_pbL),0.0), nv=max(dot(n,V),0.04), nh=max(dot(n,H),0.0), vh=max(dot(V,H),0.0);\n" \
    "  vec3 F0=mix(vec3(0.04),alb,metal);\n" \
    "  float a=rough*rough, a2=a*a, dd=nh*nh*(a2-1.0)+1.0;\n" \
    "  float D=a2/(3.14159*dd*dd+1e-5);\n" \
    "  float k=(rough+1.0)*(rough+1.0)*0.125;\n" \
    "  float G=(nl/(nl*(1.0-k)+k))*(nv/(nv*(1.0-k)+k));\n" \
    "  vec3 F=F0+(1.0-F0)*pow(1.0-vh,5.0);\n" \
    "  vec3 sun=u_pbSun*u_pb1.y;\n" \
    "  vec3 spec=min(D*G*F/(4.0*nv*max(nl,0.04)),vec3(6.0))*nl*mix(0.45,1.3,metal)*sun;\n" \
    "  vec3 hemi=mix(u_pbGnd,u_pbSky,dot(n,u_pbU)*0.5+0.5)*u_pb1.z*e.a;\n" \
    "  vec3 diff=alb*(1.0-metal)*(1.0-F)*(nl*sun+hemi);\n" \
    "  vec4 r=rough*vec4(-1.0,-0.0275,-0.572,0.022)+vec4(1.0,0.0425,1.04,-0.04);\n" \
    "  float a4=min(r.x*r.x,exp2(-9.28*nv))*r.x+r.y; vec2 ab=vec2(-1.04,1.04)*a4+r.zw;\n" \
    "  vec3 ibl=pbr_env(reflect(-V,n),rough)*(F0*ab.x+ab.y*mix(0.45,1.0,metal))*mix(0.26,1.0,metal)*u_pb1.w*e.a;\n" \
    "  float edge=pow(1.0-max(dot(N,V),0.0),3.0);\n" \
    "  vec3 rim=(u_pbSky*0.6+sun*0.4)*edge*u_pb0.z*kart*(0.35+0.65*max(dot(N,u_pbU),0.0));\n" \
    "  vec3 c=diff+spec+ibl+rim+e.rgb*u_pb0.y;\n" \
    "  return pow(max(c,vec3(0.0)),vec3(1.0/2.2));\n" \
    "}\n"
#endif
