// zen-shell.c — WM minimalista en Xlib con dock inferior (Apps | Taskmanager | Clear | X derecha)
// Compilar: gcc zen-shell.c -o zen-shell -lX11

#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/Xutil.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DOCK_HEIGHT 60
#define MAX_TASKS   128

typedef struct { Window win; char name[128]; } Task;

static Display *dpy; static int screen; static Window root;
static Window dock_win = 0; static GC gc;
static unsigned long col_bg, col_fg, col_sel, col_red, col_hint;
static Task tasks[MAX_TASKS]; static int ntasks = 0;

static const int icon_block_w = 48, divider_pad = 56, chip_pad = 12, chip_w = 160, chip_margin = 0;

static void spawn(const char *cmd) {
    if (fork() == 0) { setsid(); execl("/bin/sh","sh","-c",cmd,(char*)NULL); _exit(127); }
}

static int is_zen_web(Window w) {
    XClassHint hint;
    if (XGetClassHint(dpy, w, &hint)) {
        int ok = 0;
        if (hint.res_name && strcasecmp(hint.res_name, "Zen-Web") == 0) ok = 1;
        if (hint.res_class && strcasecmp(hint.res_class, "Zen-Web") == 0) ok = 1;
        if (hint.res_name) XFree(hint.res_name);
        if (hint.res_class) XFree(hint.res_class);
        return ok;
    }
    return 0;
}

static void get_window_name(Window w, char *out, size_t outlen) {
    out[0] = '\0';
    XTextProperty tp;
    if (XGetWMName(dpy, w, &tp) && tp.nitems && tp.value) {
        strncpy(out, (const char*)tp.value, outlen-1); out[outlen-1] = '\0';
        if (tp.value) XFree(tp.value); return;
    }
    XClassHint hint;
    if (XGetClassHint(dpy, w, &hint)) {
        const char *src = hint.res_class ? hint.res_class : (hint.res_name ? hint.res_name : "App");
        strncpy(out, src, outlen-1); out[outlen-1] = '\0';
        if (hint.res_name) XFree(hint.res_name); if (hint.res_class) XFree(hint.res_class); return;
    }
    strncpy(out, "App", outlen-1); out[outlen-1] = '\0';
}

static void fullscreen_window(Window win, int reserve_dock_bottom) {
    int sw = DisplayWidth(dpy, screen), sh = DisplayHeight(dpy, screen);
    XWindowChanges wc; wc.x = 0; wc.y = 0;
    wc.width = sw; wc.height = reserve_dock_bottom ? (sh - DOCK_HEIGHT) : sh;
    wc.stack_mode = Above;
    XConfigureWindow(dpy, win, CWX|CWY|CWWidth|CWHeight|CWStackMode, &wc);
    XSetInputFocus(dpy, win, RevertToPointerRoot, CurrentTime);
}

static void color_setup(void) {
    Colormap cmap = DefaultColormap(dpy, screen); XColor c;
    XAllocNamedColor(dpy, cmap, "#202020", &c, &c); col_bg = c.pixel;
    XAllocNamedColor(dpy, cmap, "#E0E0E0", &c, &c); col_fg = c.pixel;
    XAllocNamedColor(dpy, cmap, "#404040", &c, &c); col_sel = c.pixel;
    XAllocNamedColor(dpy, cmap, "#CC3333", &c, &c); col_red = c.pixel;
    XAllocNamedColor(dpy, cmap, "#606060", &c, &c); col_hint = c.pixel;
}

static void create_dock(void) {
    int sw = DisplayWidth(dpy, screen), sh = DisplayHeight(dpy, screen);
    XSetWindowAttributes wa; wa.override_redirect = True; wa.background_pixel = col_bg;
    wa.event_mask = ExposureMask | ButtonPressMask;
    dock_win = XCreateWindow(dpy, root, 0, sh-DOCK_HEIGHT, sw, DOCK_HEIGHT, 0,
        DefaultDepth(dpy, screen), InputOutput, DefaultVisual(dpy, screen),
        CWOverrideRedirect|CWBackPixel|CWEventMask, &wa);
    XMapWindow(dpy, dock_win); XRaiseWindow(dpy, dock_win);
    gc = XCreateGC(dpy, dock_win, 0, NULL); XSetForeground(dpy, gc, col_fg);
}

// Iconos
static void draw_icon_apps(int x){ XSetForeground(dpy,gc,col_fg); int s=DOCK_HEIGHT/3; if(s<18)s=18; int g=s/4; int cy=10+(DOCK_HEIGHT-20-s)/2;
 for(int r=0;r<3;r++)for(int c=0;c<3;c++){int rx=x+8+c*(s/3+g/2);int ry=cy+r*(s/3+g/2);XFillRectangle(dpy,dock_win,gc,rx,ry,s/3,s/3);} }
static void draw_icon_clear(int x){int cy=DOCK_HEIGHT/2;XSetForeground(dpy,gc,col_fg);XDrawRectangle(dpy,dock_win,gc,x+8,cy-12,28,24);XDrawLine(dpy,dock_win,gc,x+8,cy-12,x+36,cy-12);XDrawLine(dpy,dock_win,gc,x+14,cy-10,x+14,cy+12);XDrawLine(dpy,dock_win,gc,x+20,cy-10,x+20,cy+12);XDrawLine(dpy,dock_win,gc,x+26,cy-10,x+26,cy+12);}
static void draw_icon_close_right(void){int sw=DisplayWidth(dpy,screen),cy=DOCK_HEIGHT/2;XSetForeground(dpy,gc,col_red);XDrawLine(dpy,dock_win,gc,sw-28,cy-10,sw-10,cy+10);XDrawLine(dpy,dock_win,gc,sw-10,cy-10,sw-28,cy+10);}

// Tareas
static void draw_task_chip(int x,const char*name){int chip_h=DOCK_HEIGHT-20,cy=DOCK_HEIGHT/2;XSetForeground(dpy,gc,col_sel);XFillRectangle(dpy,dock_win,gc,x,10,chip_w,chip_h);XSetForeground(dpy,gc,col_fg);char buf[32];snprintf(buf,sizeof(buf),"%.28s",name?name:"App");XDrawString(dpy,dock_win,gc,x+8,cy+6,buf,strlen(buf));}

// Dock
static void draw_dock(void){
    if(!dock_win) return;
    int sw=DisplayWidth(dpy,screen);
    XSetForeground(dpy,gc,col_bg);
    XFillRectangle(dpy,dock_win,gc,0,0,sw,DOCK_HEIGHT);
    XSetForeground(dpy,gc,col_sel);
    XFillRectangle(dpy,dock_win,gc,0,DOCK_HEIGHT-1,sw,1);

    int x=8;
    draw_icon_apps(x); x+=icon_block_w;

    // Línea divisoria antes de chips
    x += divider_pad;
    XSetForeground(dpy,gc,col_hint);
    XDrawLine(dpy,dock_win,gc,x,8,x,DOCK_HEIGHT-8);

    int tx = x + chip_pad;
    for(int i=0;i<ntasks;i++){
        draw_task_chip(tx,tasks[i].name);
        tx += chip_w + chip_margin;
        if(tx > sw - (icon_block_w + 48)) break;
    }

    // Clear junto a la X
    draw_icon_close_right();
    draw_icon_clear(sw - icon_block_w - 40);
}

// ---------- Gestión de tareas ----------

static void add_task(Window w) {
    if (ntasks >= MAX_TASKS) return;
    tasks[ntasks].win = w;
    get_window_name(w, tasks[ntasks].name, sizeof(tasks[ntasks].name));
    ntasks++;
}

static void remove_task(Window w) {
    for (int i = 0; i < ntasks; i++) {
        if (tasks[i].win == w) {
            for (int j = i; j < ntasks-1; j++) tasks[j] = tasks[j+1];
            ntasks--;
            if (ntasks < 0) ntasks = 0;
            break;
        }
    }
    XSync(dpy, False);
    draw_dock();
}

static int tasks_start_x(void) {
    // Apps + separador + chips
    return 8 + icon_block_w + divider_pad + chip_pad;
}

static Window task_at_position(int mx, int my) {
    int start = tasks_start_x();
    int chip_h_top = 8;
    int chip_h_bottom = DOCK_HEIGHT-8;
    if (my < chip_h_top || my > chip_h_bottom) return 0;
    if (mx < start) return 0;

    int idx = (mx - start) / (chip_w + chip_margin);
    if (idx >= 0 && idx < ntasks) return tasks[idx].win;
    return 0;
}

// ---------- Main ----------

int main(void) {
    dpy = XOpenDisplay(NULL);
    if (!dpy) { fprintf(stderr, "No se pudo abrir DISPLAY\n"); return 1; }
    screen = DefaultScreen(dpy);
    root = RootWindow(dpy, screen);

    XSelectInput(dpy, root, SubstructureRedirectMask | SubstructureNotifyMask);

    color_setup();
    create_dock();

    // Lanzar Zen-Web como fondo interactivo
    spawn("/usr/local/bin/zen-web /usr/local/share/zen-shell/index.html");

    for (;;) {
        XEvent ev; XNextEvent(dpy, &ev);
        switch (ev.type) {
            case MapRequest: {
                XMapWindow(dpy, ev.xmaprequest.window);
                if (is_zen_web(ev.xmaprequest.window)) {
                    fullscreen_window(ev.xmaprequest.window, 0);
                    XLowerWindow(dpy, ev.xmaprequest.window);
                    XRaiseWindow(dpy, dock_win);
                } else {
                    fullscreen_window(ev.xmaprequest.window, 1);
                    add_task(ev.xmaprequest.window);
                    XRaiseWindow(dpy, dock_win);
                    draw_dock();
                }
            } break;

            case ConfigureRequest: {
                XWindowChanges wc;
                wc.x = ev.xconfigurerequest.x;
                wc.y = ev.xconfigurerequest.y;
                wc.width = ev.xconfigurerequest.width;
                wc.height = ev.xconfigurerequest.height;
                wc.border_width = ev.xconfigurerequest.border_width;
                wc.sibling = ev.xconfigurerequest.above;
                wc.stack_mode = ev.xconfigurerequest.detail;
                unsigned long mask = ev.xconfigurerequest.value_mask;
                XConfigureWindow(dpy, ev.xconfigurerequest.window, mask, &wc);
            } break;

            case DestroyNotify: {
                remove_task(ev.xdestroywindow.window);
            } break;

            case Expose: {
                if (ev.xexpose.window == dock_win && ev.xexpose.count == 0) {
                    draw_dock();
                }
            } break;

            case ButtonPress: {
                int mx = ev.xbutton.x;
                int my = ev.xbutton.y;
                int sw = DisplayWidth(dpy, screen);

                int apps_x0 = 8;
                int apps_x1 = apps_x0 + icon_block_w;

                int clear_x0 = sw - icon_block_w - 40;
                int clear_x1 = clear_x0 + icon_block_w;

                // Apps → rofi con tema Zen predeterminado
                if (mx >= apps_x0 && mx <= apps_x1) {
                    spawn("rofi -show drun -show-icons");
                }
                // Clear → limpiar perfiles/caché y reiniciar Zen-Web
                else if (mx >= clear_x0 && mx <= clear_x1) {
                    spawn("rm -rf ~/.local/zen-shell ~/.local/zen-web ~/.cache/web-zen; "
                          "pkill -x zen-web; "
                          "/usr/local/bin/zen-web /usr/local/share/zen-shell/index.html");
                }
                // X global
                else if (mx >= sw - 40 && mx <= sw) {
                    Window focused;
                    int revert;
                    XGetInputFocus(dpy, &focused, &revert);
                    if (focused != None && focused != dock_win) {
                        XKillClient(dpy, focused);
                    }
                }
                // Chips → enfocar ventana
                else {
                    Window tw = task_at_position(mx, my);
                    if (tw) {
                        XRaiseWindow(dpy, tw);
                        XSetInputFocus(dpy, tw, RevertToPointerRoot, CurrentTime);
                        XRaiseWindow(dpy, dock_win);
                    }
                }
            } break;

            default: break;
        }
    }
    return 0;
}
