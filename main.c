#define GL_GLEXT_PROTOTYPES
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#include <GL/glext.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>

static volatile int sfx_shot = 0, sfx_boom = 0;

static float fsin(float x) {
    const float PI = 3.14159265f, TWO_PI = 6.2831853f;
    x -= (int)(x / TWO_PI) * TWO_PI;
    if (x > PI) x -= TWO_PI;
    if (x < -PI) x += TWO_PI;
    float y = 1.27323954f * x - 0.405284735f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static inline float ffloor(float x) {
    int i = (int)x;
    return (x < (float)i) ? (float)(i - 1) : (float)i;
}

static inline float fabsf_fast(float x) {
    return x < 0.0f ? -x : x;
}

void* audio(void* arg) {
    FILE* out_p = popen("aplay -q -r 11025 -f U8 -c 1 2>/dev/null", "w");
    if (!out_p) return 0;

    unsigned char buf[256];
    unsigned int t = 0, rng = 777;
    int lp_amb = 0, lp_boom = 0;

    for (;;) {
        for (int i = 0; i < 256; i++, t++) {
            rng = rng * 1664525u + 1013904223u;
            int noise = (int)((rng >> 24) & 0xFF) - 128;

            // Классический мрачный эмбиент Quake (низкий гул + суббас)
            lp_amb = (lp_amb * 31 + noise) >> 5;
            int sub = (((t * 3) & 255) > 128 ? 6 : -6);
            int sample = 128 + lp_amb * 2 + sub;

            // Звук плазмогана
            if (sfx_shot > 0) {
                int freq = (sfx_shot >> 3) + 12;
                int env = sfx_shot >> 4;
                sample += (((t * freq) & 255) < 128 ? env : -env);
                sfx_shot--;
            }

            // Глухой взрыв дрона
            if (sfx_boom > 0) {
                lp_boom = (lp_boom * 15 + noise) >> 4;
                int env = sfx_boom >> 5;
                sample += (lp_boom * env) >> 5;
                sfx_boom--;
            }

            buf[i] = (unsigned char)(sample < 0 ? 0 : (sample > 255 ? 255 : sample));
        }
        if (fwrite(buf, 1, 256, out_p) != 256) break;
        fflush(out_p);
        usleep(22000);
    }
    pclose(out_p);
    return 0;
}

static int wall_hit(float x, float z) {
    if (fabsf_fast(x) > 35.0f || fabsf_fast(z) > 35.0f) return 1;
    if (fabsf_fast(x) < 5.0f && fabsf_fast(z) < 5.0f) return 0;
    float lcx = x - ffloor(x / 8.0f) * 8.0f - 4.0f;
    float lcz = z - ffloor(z / 8.0f) * 8.0f - 4.0f;
    return (fabsf_fast(lcx) < 1.55f && fabsf_fast(lcz) < 1.55f);
}

static int key_down(Display* d, char km[32], KeySym ks) {
    KeyCode kc = XKeysymToKeycode(d, ks);
    return (km[kc >> 3] & (1 << (kc & 7))) != 0;
}

static const char* FS =
"#version 120\n"
"uniform vec4 u;"
"uniform vec3 p;"
"uniform vec4 b[8];"
"uniform vec4 e[6];"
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
    "float c=cos(u.w),s=sin(u.w);"
    "vec3 ro=p,rd=normalize(vec3(uv.x,uv.y,-1.35));"
    "rd.xz=mat2(c,-s,s,c)*rd.xz;"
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

int main() {
    pthread_t th;
    pthread_create(&th, 0, audio, 0);

    Display* d = XOpenDisplay(0);
    if (!d) return 1;

    int att[] = { GLX_RGBA, GLX_DOUBLEBUFFER, 0 };
    XVisualInfo* vi = glXChooseVisual(d, 0, att);
    Window r = DefaultRootWindow(d);

    XSetWindowAttributes swa = {
        .colormap = XCreateColormap(d, r, vi->visual, 0),
        .event_mask = StructureNotifyMask | ButtonPressMask
    };

    Window w = XCreateWindow(d, r, 0, 0, 800, 600, 0, vi->depth,
                             InputOutput, vi->visual, CWColormap | CWEventMask, &swa);
    XStoreName(d, w, "Q1K3 [WASD: Move/Strafe | Arrows: Turn/Move | Space: Jump | Ctrl/Click: Fire]");
    XMapWindow(d, w);

    Atom wm = XInternAtom(d, "WM_DELETE_WINDOW", 0);
    XSetWMProtocols(d, w, &wm, 1);
    glXMakeCurrent(d, w, glXCreateContext(d, vi, 0, 1));

    GLuint prg = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, &FS);
    glUseProgram(prg);
    GLint loc_u = glGetUniformLocation(prg, "u");
    GLint loc_p = glGetUniformLocation(prg, "p");
    GLint loc_b = glGetUniformLocation(prg, "b");
    GLint loc_e = glGetUniformLocation(prg, "e");

    float px = 0.0f, py = 1.7f, pz = 0.0f, vy = 0.0f, yaw = 0.0f;
    float time = 0.0f, W = 800.0f, H = 600.0f;
    int cd = 0, click_fire = 0;

    float bul[8][4] = {0}, bvel[8][3] = {0};
    float enm[6][4] = {
        {-12, 1.8f, -12, 1}, {12, 2.2f, -14, 1}, {-16, 1.6f, 10, 1},
        {16, 2.0f, 14, 1},   {0, 2.4f, -22, 1},  {0, 1.8f, 22, 1}
    };
    char km[32];

    for (;;) {
        click_fire = 0;
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == wm) _exit(0);
            if (e.type == ButtonPress && e.xbutton.button == 1) click_fire = 1;
            if (e.type == ConfigureNotify) {
                W = e.xconfigure.width;
                H = e.xconfigure.height;
                glViewport(0, 0, (int)W, (int)H);
            }
        }

        XQueryKeymap(d, km);
        if (key_down(d, km, XK_Escape)) _exit(0);

        if (key_down(d, km, XK_Left))  yaw += 0.055f;
        if (key_down(d, km, XK_Right)) yaw -= 0.055f;

        float fx = -fsin(yaw), fz = -fsin(yaw + 1.570796f);
        float rx = -fz,        rz = fx;
        float dx = 0.0f, dz = 0.0f;

        if (key_down(d, km, XK_w) || key_down(d, km, XK_Up))   { dx += fx * 0.24f; dz += fz * 0.24f; }
        if (key_down(d, km, XK_s) || key_down(d, km, XK_Down)) { dx -= fx * 0.24f; dz -= fz * 0.24f; }
        if (key_down(d, km, XK_a)) { dx -= rx * 0.22f; dz -= rz * 0.22f; }
        if (key_down(d, km, XK_d)) { dx += rx * 0.22f; dz += rz * 0.22f; }

        if (!wall_hit(px + dx, pz)) px += dx;
        if (!wall_hit(px, pz + dz)) pz += dz;

        if (key_down(d, km, XK_space) && py <= 1.71f) vy = 0.22f;
        vy -= 0.015f;
        py += vy;
        if (py < 1.7f) { py = 1.7f; vy = 0.0f; }

        if (cd > 0) cd--;
        if ((key_down(d, km, XK_Control_L) || click_fire) && cd == 0) {
            for (int i = 0; i < 8; i++) {
                if (bul[i][3] < 0.5f) {
                    bul[i][0] = px + fx * 0.6f;
                    bul[i][1] = py - 0.15f;
                    bul[i][2] = pz + fz * 0.6f;
                    bul[i][3] = 1.0f;
                    bvel[i][0] = fx * 0.95f;
                    bvel[i][1] = -0.05f;
                    bvel[i][2] = fz * 0.95f;
                    cd = 10;
                    sfx_shot = 950;
                    break;
                }
            }
        }

        for (int i = 0; i < 8; i++) {
            if (bul[i][3] > 0.5f) {
                bul[i][0] += bvel[i][0];
                bul[i][1] += bvel[i][1];
                bul[i][2] += bvel[i][2];
                if (wall_hit(bul[i][0], bul[i][2]) || bul[i][1] < 0.1f) {
                    bul[i][3] = 0.0f;
                    continue;
                }
                for (int j = 0; j < 6; j++) {
                    if (enm[j][3] > 0.01f) {
                        float ex = bul[i][0] - enm[j][0];
                        float ey = bul[i][1] - enm[j][1];
                        float ez = bul[i][2] - enm[j][2];
                        if (ex * ex + ey * ey + ez * ez < 1.2f) {
                            bul[i][3] = 0.0f;
                            enm[j][3] = -120.0f;
                            sfx_boom = 2800;
                            break;
                        }
                    }
                }
            }
        }

        for (int j = 0; j < 6; j++) {
            if (enm[j][3] > 0.01f) {
                float a = time * 0.8f + j * 1.1f;
                float nx = enm[j][0] + fsin(a) * 0.08f;
                float nz = enm[j][2] + fsin(a + 1.57f) * 0.08f;
                if (!wall_hit(nx, nz)) {
                    enm[j][0] = nx;
                    enm[j][2] = nz;
                }
                enm[j][1] = 1.8f + fsin(time * 2.5f + j) * 0.35f;
            } else {
                enm[j][3] += 1.0f;
                if (enm[j][3] >= 0.0f) enm[j][3] = 1.0f;
                }
            }
            glUniform4f(loc_u, W, H, time += 0.016f, yaw);
            glUniform3f(loc_p, px, py, pz);
            glUniform4fv(loc_b, 8, &bul[0][0]);
            glUniform4fv(loc_e, 6, &enm[0][0]);
            glRects(-1, -1, 1, 1);
            glXSwapBuffers(d, w);
            usleep(16000);
       }
}
