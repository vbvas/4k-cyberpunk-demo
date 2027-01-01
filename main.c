#define GL_GLEXT_PROTOTYPES
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#include <GL/glext.h>
#include <unistd.h>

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

// Возвращает высоту поверхности под точкой (x, z): 0.0 для дороги или высоту крыши дома
static float surface_h(float x, float z) {
    float idx = ffloor(x / 6.0f);
    float idz = ffloor(z / 6.0f);

    float s = fsin(idx * 127.1f + idz * 311.7f) * 43758.5f;
    float r = s - ffloor(s);
    if (r <= 0.25f) return 0.0f;

    float lcx = x - idx * 6.0f - 3.0f;
    float lcz = z - idz * 6.0f - 3.0f;
    if (fabsf_fast(lcx) < 2.35f && fabsf_fast(lcz) < 2.35f) {
        return 3.0f + r * 16.0f;
    }
    return 0.0f;
}

static int key_down(Display* d, char km[32], KeySym ks) {
    KeyCode kc = XKeysymToKeycode(d, ks);
    return (km[kc >> 3] & (1 << (kc & 7))) != 0;
}

static const char* FS =
"#version 120\n"
"uniform vec4 u;" // xy = разрешение, z = время, w = yaw (рыскание)
"uniform vec4 p;" // xyz = позиция ховеркара, w = roll (крен при повороте)
"float hsh(vec2 q){return fract(sin(dot(q,vec2(127.1,311.7)))*43758.5);}"
"float map(vec3 q){"
    "vec2 id=floor(q.xz/6.);"
    "vec2 lc=mod(q.xz,6.)-3.;"
    "float r=hsh(id);"
    "float bh=r>.25 ? 3.+r*16. : 0.;"
    "vec2 d=abs(lc)-vec2(1.8,1.8);"
    "float b=length(max(vec2(d.x,q.y-bh),0.))+min(max(d.x,max(d.y,q.y-bh)),0.);"
    "b=max(b,d.y);"
    "return min(q.y,b);"
"}"
"void main(){"
    "vec2 uv=(gl_FragCoord.xy*2.-u.xy)/u.y;"
    "float cr=cos(p.w),sr=sin(p.w);"
    "uv=mat2(cr,-sr,sr,cr)*uv;" // Крен камеры при виражах ховеркара
    "float c=cos(u.w),s=sin(u.w);"
    "vec3 ro=p.xyz,rd=normalize(vec3(uv.x,uv.y-.12,-1.4));"
    "rd.xz=mat2(c,-s,s,c)*rd.xz;"
    "float t=0.,d;"
    "for(int i=0;i<96;i++){"
        "d=map(ro+rd*t);"
        "if(d<.01*t||t>90.)break;"
        "t+=d*.75;"
    "}"
    "vec3 sky=vec3(.04,.01,.09)+vec3(.18,.04,.28)*pow(max(1.-abs(rd.y),0.),4.);"
    "vec3 col=sky;"
    "if(t<90.){"
        "vec3 pos=ro+rd*t;"
        "vec2 id=floor(pos.xz/6.);"
        "if(pos.y<.05){"
            "float lane=step(.92,abs(sin(pos.x*1.047)))+step(.92,abs(sin(pos.z*1.047)));"
            "float car=step(.96,sin(pos.x*2.+u.z*12.+id.y*5.))+step(.96,sin(pos.z*2.-u.z*10.+id.x*7.));"
            "col=vec3(.02,.02,.04)+lane*vec3(0.,.5,.8)*.35+car*vec3(1.,.15,.4);"
        "}else{"
            "vec2 win=fract(pos.xy*vec2(2.5,1.8)+pos.zy*vec2(2.5,1.8));"
            "float on=step(.62,hsh(floor(pos.xz*2.5)+floor(pos.y*1.8)*13.));"
            "float frame=step(.2,win.x)*step(.25,win.y);"
            "vec3 neon=mix(vec3(0.,.85,1.),vec3(1.,.1,.65),hsh(id));"
            "col=vec3(.03,.03,.06)+neon*on*frame*(.6+.4*sin(u.z*3.+id.x));"
            "if(fract(pos.y*.5)>.94)col+=neon*.6;"
        "}"
        "col=mix(col,sky,smoothstep(22.,90.,t));"
    "}"
    "gl_FragColor=vec4(pow(col,vec3(.4545)),1.);"
"}";

int main() {
    Display* d = XOpenDisplay(0);
    if (!d) return 1;

    int att[] = { GLX_RGBA, GLX_DOUBLEBUFFER, 0 };
    XVisualInfo* vi = glXChooseVisual(d, 0, att);
    Window r = DefaultRootWindow(d);

    XSetWindowAttributes swa = {
        .colormap = XCreateColormap(d, r, vi->visual, 0),
        .event_mask = StructureNotifyMask
    };

    Window w = XCreateWindow(d, r, 0, 0, 800, 600, 0, vi->depth,
                             InputOutput, vi->visual, CWColormap | CWEventMask, &swa);
    XStoreName(d, w, "4K Hovercar [WASD: Thrust/Turn | Space/Shift: Hover | ESC]");
    XMapWindow(d, w);

    Atom wm = XInternAtom(d, "WM_DELETE_WINDOW", 0);
    XSetWMProtocols(d, w, &wm, 1);
    glXMakeCurrent(d, w, glXCreateContext(d, vi, 0, 1));

    GLuint prg = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, &FS);
    glUseProgram(prg);
    GLint loc_u = glGetUniformLocation(prg, "u");
    GLint loc_p = glGetUniformLocation(prg, "p");

    // Координаты, векторы скорости, угловая скорость и крен
    float px = 0.0f, py = 4.0f, pz = 0.0f;
    float vx = 0.0f, vy = 0.0f, vz = 0.0f;
    float yaw = 0.0f, vyaw = 0.0f, roll = 0.0f;
    float time = 0.0f, W = 800.0f, H = 600.0f;
    char km[32];

    for (;;) {
        while (XPending(d)) {
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == ClientMessage && (Atom)e.xclient.data.l[0] == wm) return 0;
            if (e.type == ConfigureNotify) {
                W = e.xconfigure.width;
                H = e.xconfigure.height;
                glViewport(0, 0, (int)W, (int)H);
            }
        }

        XQueryKeymap(d, km);
        if (key_down(d, km, XK_Escape)) return 0;

        // Плавный поворот с инерцией и креном корпуса (roll)
        float turn_in = 0.0f;
        if (key_down(d, km, XK_a)) turn_in += 1.0f;
        if (key_down(d, km, XK_d)) turn_in -= 1.0f;
        vyaw = vyaw * 0.84f + turn_in * 0.0085f;
        yaw += vyaw;
        roll = roll * 0.88f + turn_in * 0.025f; // Наклон камеры в сторону поворота

        // Тяга двигателей вперёд/назад (W/S)
        float fx = -fsin(yaw), fz = -fsin(yaw + 1.570796f);
        float thrust = 0.0f;
        if (key_down(d, km, XK_w)) thrust += 0.026f;
        if (key_down(d, km, XK_s)) thrust -= 0.018f;

        vx = vx * 0.955f + fx * thrust;
        vz = vz * 0.955f + fz * thrust;

        // Вертикальная физика: гравитация + тяга антиграва + воздушная подушка над поверхностью
        vy -= 0.011f; // Гравитация
        if (key_down(d, km, XK_space))   vy += 0.028f; // Подъём
        if (key_down(d, km, XK_Shift_L)) vy -= 0.018f; // Снижение

        float floor_h = surface_h(px, pz);
        float hover_target = floor_h + 2.2f; // Высота парения воздушной подушки
        if (py < hover_target) {
            vy += (hover_target - py) * 0.035f; // Упругое отталкивание от дороги или крыши
        }
        vy *= 0.92f; // Вертикальное демпфирование

        // Столкновения со стенами зданий с упругим отскоком
        if (py < surface_h(px + vx, pz) - 0.35f) {
            vx = -vx * 0.55f; // Отскок по X
        } else {
            px += vx;
        }

        if (py < surface_h(px, pz + vz) - 0.35f) {
            vz = -vz * 0.55f; // Отскок по Z
        } else {
            pz += vz;
        }

        py += vy;
        float min_y = surface_h(px, pz) + 0.75f;
        if (py < min_y) {
            py = min_y;
            if (vy < 0.0f) vy = -vy * 0.3f;
        }

        glUniform4f(loc_u, W, H, time += 0.016f, yaw);
        glUniform4f(loc_p, px, py, pz, roll);

        glRects(-1, -1, 1, 1);
        glXSwapBuffers(d, w);
        usleep(16000);
    }
}
