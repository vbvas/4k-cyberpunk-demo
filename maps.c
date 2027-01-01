#include "maps.h"

static inline float ffloor(float x) {
    int i = (int)x;
    return (x < (float)i) ? (float)(i - 1) : (float)i;
}

static inline float fabsf_fast(float x) {
    return x < 0.0f ? -x : x;
}

int wall_hit(float x, float z) {
    if (fabsf_fast(x) > 35.0f || fabsf_fast(z) > 35.0f) return 1;
    if (fabsf_fast(x) < 5.0f && fabsf_fast(z) < 5.0f) return 0;
    float lcx = x - ffloor(x / 8.0f) * 8.0f - 4.0f;
    float lcz = z - ffloor(z / 8.0f) * 8.0f - 4.0f;
    return (fabsf_fast(lcx) < 1.55f && fabsf_fast(lcz) < 1.55f);
}

const char* MAP_SHADER =
"#version 120\n"
"uniform vec4 u;"      // xy = разрешение, z = время, w = yaw
"uniform vec4 p;"      // xyz = позиция игрока, w = pitch (взгляд вверх/вниз)
"uniform vec4 b[8];"   // снаряды
"uniform vec4 e[6];"   // дроны
"float hsh(vec2 q){return fract(sin(dot(q,vec2(127.1,311.7)))*43758.5);}"
"float map(vec3 q){"
    "float fl=q.y,cl=5.5-q.y,wl=35.6-max(abs(q.x),abs(q.z));"
    "vec2 lc=mod(q.xz,8.)-4.;"
    "float mask=step(5.,max(abs(q.x),abs(q.z)));"
    "vec2 d=abs(lc)-vec2(1.15);"
    "float col=mix(99.,length(max(d,0.))+min(max(d.x,d.y),0.),mask);"
    "float env=min(min(fl,cl),min(wl,col));"
    "for(int i=0;i<6;i++)if(e[i].w>.01){"
        "vec3 dq=q-e[i].xyz;"
        "env=min(env,min(length(dq)-.65,abs(length(dq.xz)-.85)+abs(dq.y)-.1));"
    "}"
    "return env;"
"}"
"void main(){"
    "vec2 uv=(gl_FragCoord.xy*2.-u.xy)/u.y;"
    "float cy=cos(u.w),sy=sin(u.w),cp=cos(p.w),sp=sin(p.w);"
    "vec3 ro=p.xyz,rd=normalize(vec3(uv.x,uv.y,-1.35));"
    "rd.yz=mat2(cp,-sp,sp,cp)*rd.yz;" // Наклон камеры вверх/вниз (W/S)
    "rd.xz=mat2(cy,-sy,sy,cy)*rd.xz;" // Поворот влево/вправо
    "float t=0.,d,glow=0.;"
    "for(int i=0;i<84;i++){"
        "vec3 pos=ro+rd*t;d=map(pos);"
        "for(int j=0;j<8;j++)if(b[j].w>.5){"
            "float bd=length(pos-b[j].xyz);"
            "glow+=.018/(bd*bd+.04);d=min(d,bd-.12);"
        "}"
        "if(d<.008*t||t>65.)break;"
        "t+=d*.8;"
    "}"
    "vec3 col=vec3(.02,.015,.01);"
    "if(t<65.){"
        "vec3 pos=ro+rd*t;vec2 eps=vec2(.02,0.);"
        "vec3 n=normalize(vec3(map(pos+eps.xyy)-map(pos-eps.xyy),map(pos+eps.yxy)-map(pos-eps.yxy),map(pos+eps.yyx)-map(pos-eps.yyx)));"
        "float grit=hsh(floor(pos.xz*6.)+floor(pos.y*6.)*17.);"
        "vec3 mat=mix(vec3(.24,.19,.15),vec3(.12,.11,.1),grit);"
        "if(pos.y<.05)mat*=step(.04,fract(pos.x*.5))*step(.04,fract(pos.z*.5))*.7+.3;"
        "for(int i=0;i<6;i++)if(e[i].w>.01&&length(pos-e[i].xyz)<.95){"
            "mat=vec3(.9,.25,.05)+vec3(1.,.8,.2)*step(.5,sin(pos.y*20.+u.z*15.));"
        "}"
        "float dif=max(dot(n,normalize(vec3(.3,.9,-.4))),0.)*.65+.15;"
        "vec3 dyn=vec3(0.);"
        "for(int j=0;j<8;j++)if(b[j].w>.5){"
            "vec3 lv=b[j].xyz-pos;float ld=length(lv);"
            "dyn+=vec3(.1,.75,1.)*max(dot(n,lv/ld),0.)/(ld*ld*.25+.2);"
        "}"
        "col=(mat*dif+mat*dyn)*exp(-t*.035);"
    "}"
    "col+=vec3(.15,.75,1.)*glow;"
    "float ch=step(length(uv),0.018)*step(0.006,length(uv));"
    "col=mix(col,vec3(.2,1.,.4),ch*.8);"
    "gl_FragColor=vec4(pow(col,vec3(.4545)),1.);"
"}";
