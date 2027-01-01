#define GL_GLEXT_PROTOTYPES
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <GL/glx.h>
#include <GL/glext.h>
#include <pthread.h>
#include <unistd.h>
#include <stdio.h>
#include "maps.h"

static volatile int sfx_shot = 0, sfx_boom = 0;

static float fsin(float x) {
    const float PI = 3.14159265f, TWO_PI = 6.2831853f;
    x -= (int)(x / TWO_PI) * TWO_PI;
    if (x > PI) x -= TWO_PI;
    if (x < -PI) x += TWO_PI;
    float y = 1.27323954f * x - 0.405284735f * x * (x < 0 ? -x : x);
    return 0.225f * (y * (y < 0 ? -y : y) - y) + y;
}

static inline float fcos(float x) {
    return fsin(x + 1.5707963f);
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

            lp_amb = (lp_amb * 31 + noise) >> 5;
            int sub = (((t * 3) & 255) > 128 ? 6 : -6);
            int sample = 128 + lp_amb * 2 + sub;

            if (sfx_shot > 0) {
                int freq = (sfx_shot >> 3) + 12;
                int env = sfx_shot >> 4;
                sample += (((t * freq) & 255) < 128 ? env : -env);
                sfx_shot--;
            }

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

static int key_down(Display* d, char km[32], KeySym ks) {
    KeyCode kc = XKeysymToKeycode(d, ks);
    return (km[kc >> 3] & (1 << (kc & 7))) != 0;
}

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
    XStoreName(d, w, "Q1K3 [Arrows: Move/Turn | AD: Strafe | WS: Look Up/Down | Space: Jump | Ctrl: Fire]");
    XMapWindow(d, w);

    Atom wm = XInternAtom(d, "WM_DELETE_WINDOW", 0);
    XSetWMProtocols(d, w, &wm, 1);
    glXMakeCurrent(d, w, glXCreateContext(d, vi, 0, 1));

    GLuint prg = glCreateShaderProgramv(GL_FRAGMENT_SHADER, 1, &MAP_SHADER);
    glUseProgram(prg);
    GLint loc_u = glGetUniformLocation(prg, "u");
    GLint loc_p = glGetUniformLocation(prg, "p");
    GLint loc_b = glGetUniformLocation(prg, "b");
    GLint loc_e = glGetUniformLocation(prg, "e");

    float px = 0.0f, py = 1.7f, pz = 0.0f, vy = 0.0f;
    float yaw = 0.0f, pitch = 0.0f;
    float time = 0.0f, W = 800.0f, H = 600.0f;
    int cd = 0, click_fire = 0;

    // 8 снарядов * 4 float (x, y, z, active) и скорости (vx, vy, vz)
    float bul[32] = {0}, bvel[24] = {0};
    // 6 дронов * 4 float (x, y, z, state)
    float enm[24] = {
        -12, 1.8f, -12, 1,  12, 2.2f, -14, 1,  -16, 1.6f, 10, 1,
         16, 2.0f,  14, 1,   0, 2.4f, -22, 1,    0, 1.8f, 22, 1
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

        // Повороты стрелками Влево/Вправо и взгляд вверх/вниз на W/S
        if (key_down(d, km, XK_Left))  yaw += 0.055f;
        if (key_down(d, km, XK_Right)) yaw -= 0.055f;
        if (key_down(d, km, XK_s)) pitch += 0.045f;
        if (key_down(d, km, XK_w)) pitch -= 0.045f;
        if (pitch >  0.85f) pitch =  0.85f;
        if (pitch < -0.85f) pitch = -0.85f;

        float fx = -fsin(yaw), fz = -fcos(yaw);
        float rx = -fz,        rz = fx;
        float dx = 0.0f, dz = 0.0f;

        // Движение вперёд/назад стрелками Вверх/Вниз и стрейфы на A/D
        if (key_down(d, km, XK_Up))   { dx += fx * 0.24f; dz += fz * 0.24f; }
        if (key_down(d, km, XK_Down)) { dx -= fx * 0.24f; dz -= fz * 0.24f; }
        if (key_down(d, km, XK_a))    { dx -= rx * 0.22f; dz -= rz * 0.22f; }
        if (key_down(d, km, XK_d))    { dx += rx * 0.22f; dz += rz * 0.22f; }

        if (!wall_hit(px + dx, pz)) px += dx;
        if (!wall_hit(px, pz + dz)) pz += dz;

        if (key_down(d, km, XK_space) && py <= 1.71f) vy = 0.22f;
        vy -= 0.015f;
        py += vy;
        if (py < 1.7f) { py = 1.7f; vy = 0.0f; }

        // Стрельба с учётом угла взгляда вверх/вниз (pitch)
        if (cd > 0) cd--;
        if ((key_down(d, km, XK_Control_L) || click_fire) && cd == 0) {
            float cp = fcos(pitch), sp = fsin(pitch);
            for (int i = 0; i < 8; i++) {
                int k = i * 4, v = i * 3;
                if (bul[k + 3] < 0.5f) {
                    bul[k + 0] = px + fx * cp * 0.6f;
                    bul[k + 1] = py + sp * 0.6f - 0.1f;
                    bul[k + 2] = pz + fz * cp * 0.6f;
                    bul[k + 3] = 1.0f;
                    bvel[v + 0] = fx * cp * 0.95f;
                    bvel[v + 1] = sp * 0.95f;
                    bvel[v + 2] = fz * cp * 0.95f;
                    cd = 10;
                    sfx_shot = 950;
                    break;
                }
            }
        }

        for (int i = 0; i < 8; i++) {
            int k = i * 4, v = i * 3;
            if (bul[k + 3] > 0.5f) {
                bul[k + 0] += bvel[v + 0];
                bul[k + 1] += bvel[v + 1];
                bul[k + 2] += bvel[v + 2];
                if (wall_hit(bul[k + 0], bul[k + 2]) || bul[k + 1] < 0.1f || bul[k + 1] > 5.4f) {
                    bul[k + 3] = 0.0f;
                    continue;
                }
                for (int j = 0; j < 6; j++) {
                    int m = j * 4;
                    if (enm[m + 3] > 0.01f) {
                        float ex = bul[k + 0] - enm[m + 0];
                        float ey = bul[k + 1] - enm[m + 1];
                        float ez = bul[k + 2] - enm[m + 2];
                        if (ex * ex + ey * ey + ez * ez < 1.2f) {
                            bul[k + 3] = 0.0f;
                            enm[m + 3] = -120.0f;
                            sfx_boom = 2800;
                            break;
                        }
                    }
                }
            }
        }

        for (int j = 0; j < 6; j++) {
            int m = j * 4;
            if (enm[m + 3] > 0.01f) {
                float a = time * 0.8f + j * 1.1f;
                float nx = enm[m + 0] + fsin(a) * 0.08f;
                float nz = enm[m + 2] + fcos(a) * 0.08f;
                if (!wall_hit(nx, nz)) {
                    enm[m + 0] = nx;
                    enm[m + 2] = nz;
                }
                enm[m + 1] = 2.2f + fsin(time * 2.5f + j) * 0.7f;
            } else {
                enm[m + 3] += 1.0f;
                if (enm[m + 3] >= 0.0f) enm[m + 3] = 1.0f;
            }
        }

        glUniform4f(loc_u, W, H, time += 0.016f, yaw);
        glUniform4f(loc_p, px, py, pz, pitch);
        glUniform4fv(loc_b, 8, bul);
        glUniform4fv(loc_e, 6, enm);

        glRects(-1, -1, 1, 1);
        glXSwapBuffers(d, w);
        usleep(16000);
    }
}
