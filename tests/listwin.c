#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>

static void walk(Display *d, Window w, int depth) {
    Window r, p, *kids = NULL; unsigned int n = 0;
    XWindowAttributes a;
    char *name = NULL;
    XClassHint ch = {0};
    if (XGetWindowAttributes(d, w, &a)) {
        XFetchName(d, w, &name);
        XGetClassHint(d, w, &ch);
        printf("%*s0x%lx map=%d %dx%d+%d+%d class=%s name=%s\n", depth * 2, "", w,
               a.map_state, a.width, a.height, a.x, a.y,
               ch.res_class ? ch.res_class : "-", name ? name : "-");
        if (name) XFree(name);
        if (ch.res_name) XFree(ch.res_name);
        if (ch.res_class) XFree(ch.res_class);
    }
    if (XQueryTree(d, w, &r, &p, &kids, &n)) {
        for (unsigned int i = 0; i < n; i++) walk(d, kids[i], depth + 1);
        if (kids) XFree(kids);
    }
}
int main(void) {
    Display *d = XOpenDisplay(NULL);
    if (!d) return 1;
    walk(d, DefaultRootWindow(d), 0);
    XCloseDisplay(d);
    return 0;
}
