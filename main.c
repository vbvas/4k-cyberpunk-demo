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

// Точная копия хэша и геометрии из GLSL-шейдера для проверки коллизий
static int collides(float x, float y, float z) {
    if (y < 1.0f) return 1; // Пол (земля/дорога)

    float idx = ffloor(x / 6.0f);
    float idz = ffloor(z / 6.0f);

    // fract(sin(dot(id, vec2(127.1, 311.7))) * 43758.5)
    float s = fsin(idx * 127.1f + idz * 311.7f) * 43758.5f;
    float r = s - ffloor(s);

    if (r <= 0.25f) return 0; // Широкий проспект без здания

    float bh = 3.0f + r * 16.0f; // Высота конкретного небоскрёба
    if (y > bh + 0.6f) return 0; // Камера летит выше крыши

    float lcx = x - idx * 6.0f - 3.0f;
    float lcz = z - idz * 6.0f - 3.0f;

    // 1.8 (половина ширины дома) + 0.55 (радиус камеры) = 2.35
    return (fabsf_fast(lcx) < 2.35f && fabsf_fast(lcz) < 2.35f);
}

static int key_down(Display* d, char km[32], KeySym ks) {
    KeyCode kc = XKeysymToKeycode(d, ks);
    return (km[kc >> 3] & (1 << (kc & 7))) != 0;
}

static const char* FS =
"#version 120\n"
"uniform vec4 u;"
"uniform vec3 p;"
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
    "float c=cos(u.w),s=sin(u.w);"
    "vec3 ro=p,rd=normalize(vec3(uv.x,uv.y-.12,-1.4));"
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
    XStoreName(d, w, "4K Cyberpunk City [WASD | Space/Shift | ESC]");
    XMapWindow(d, w);

    Atom wm = XInternAtom(d, "WM_DELETE_WINDOW", 0);
    XSetWMProtocols(d, w, &wm, 1);
    glXMakeCurrent(d, w, glXCreateContext(d, vi, 0, 1));

    GLuint prg = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, &FS);
    glUseProgram(prg);
    GLint loc_u = glGetUniformLocation(prg, "u");
    GLint loc_p = glGetUniformLocation(prg, "p");

    // Стартуем на проспекте (x=0, z=0), чтобы не появиться внутри дома
    float px = 0.0f, py = 7.5f, pz = 0.0f, yaw = 0.0f, time = 0.0f, W = 800.0f, H = 600.0f;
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
        if (key_down(d, km, XK_a)) yaw += 0.045f;
        if (key_down(d, km, XK_d)) yaw -= 0.045f;

        float fx = -fsin(yaw), fz = -fsin(yaw + 1.570796f);
        float dx = 0.0f, dy = 0.0f, dz = 0.0f;

        if (key_down(d, km, XK_w)) { dx += fx * 0.35f; dz += fz * 0.35f; }
        if (key_down(d, km, XK_s)) { dx -= fx * 0.35f; dz -= fz * 0.35f; }
        if (key_down(d, km, XK_space))   dy += 0.25f;
        if (key_down(d, km, XK_Shift_L)) dy -= 0.25f;

        // Раздельная проверка коллизий по осям X, Y, Z для плавного скольжения вдоль стен
        if (!collides(px + dx, py, pz)) px += dx;
        if (!collides(px, py, pz + dz)) pz += dz;
        if (!collides(px, py + dy, pz)) py += dy;

        glUniform4f(loc_u, W, H, time += 0.016f, yaw);
        glUniform3f(loc_p, px, py, pz);

        glRects(-1, -1, 1, 1);
        glXSwapBuffers(d, w);
        usleep(16000);
    }
}
