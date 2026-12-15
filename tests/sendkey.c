#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static Window find_named(Display *d, Window w, const char *want) {
    Window r, p, *kids = NULL; unsigned int n = 0;
    char *name = NULL;
    if (XFetchName(d, w, &name) && name) {
        if (strstr(name, want)) { XFree(name); return w; }
        XFree(name);
    }
    Window found = None;
    if (XQueryTree(d, w, &r, &p, &kids, &n)) {
        for (unsigned int i = 0; i < n && found == None; i++) found = find_named(d, kids[i], want);
        if (kids) XFree(kids);
    }
    return found;
}

static Window deepest_mapped(Display *d, Window w) {
    Window r, p, *kids = NULL; unsigned int n = 0;
    Window best = None;
    XWindowAttributes a;
    if (XGetWindowAttributes(d, w, &a) && a.map_state == IsViewable) best = w;
    if (XQueryTree(d, w, &r, &p, &kids, &n)) {
        for (unsigned int i = 0; i < n; i++) {
            Window c = deepest_mapped(d, kids[i]);
            if (c != None) best = c;
        }
        if (kids) XFree(kids);
    }
    return best;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <key> [hold_ms] [window_substr]\n", argv[0]);
        return 2;
    }
    const char *keyname = argv[1];
    int hold_ms = argc > 2 ? atoi(argv[2]) : 80;
    const char *want = argc > 3 ? argv[3] : NULL;
    Display *dpy = XOpenDisplay(NULL);
    if (!dpy) { fprintf(stderr, "no display\n"); return 1; }
    Window root = DefaultRootWindow(dpy);
    Window target = want ? find_named(dpy, root, want) : root;
    if (target == None) { fprintf(stderr, "window not found\n"); return 1; }
    Window focus = deepest_mapped(dpy, target);
    if (focus == None) focus = target;
    XSetInputFocus(dpy, focus, RevertToParent, CurrentTime);
    XFlush(dpy);
    usleep(30000);

    KeySym ks = XStringToKeysym(keyname);
    if (ks == NoSymbol) { fprintf(stderr, "bad keysym %s\n", keyname); return 1; }
    KeyCode kc = XKeysymToKeycode(dpy, ks);
    if (!kc) { fprintf(stderr, "no keycode for %s\n", keyname); return 1; }
    XTestFakeKeyEvent(dpy, kc, True, CurrentTime);
    XFlush(dpy);
    usleep(hold_ms * 1000);
    XTestFakeKeyEvent(dpy, kc, False, CurrentTime);
    XFlush(dpy);
    XCloseDisplay(dpy);
    return 0;
}
