/* XGLQuake standalone benchmark. GPL-2.0-or-later; see COPYING.
 * Window events against a mock X queue: no X server, XGL or graphics.
 * Choosing a visual makes a window for each TrueColor visual and destroys
 * all but one, so notices of windows destroyed are in the queue before the
 * chosen window is ever shown. Only its own may end the run. */
#include <assert.h>
#include "../xgl.c"

static int display_token;
static XEvent queue[8];
static int queued, taken, syncs;
static int shown_width, shown_height;
static double now;

int xb_cancel_requested(void) { return 0; }
double xb_now(void) { now += .01; return now; }
int ConnectionNumber(Display *display) { (void)display; return 0; }
int XPending(Display *display) { (void)display; return queued - taken; }
int XNextEvent(Display *display, XEvent *event)
{
    (void)display;
    assert(taken < queued);
    *event = queue[taken++];
    return 0;
}
int XGetWindowAttributes(Display *display, Window window, XWindowAttributes *attributes)
{
    (void)display;
    assert(window == b.window && window);
    attributes->width = shown_width; attributes->height = shown_height;
    attributes->map_state = IsViewable;
    return 1;
}
int XSync(Display *display, Bool discard) { (void)display; (void)discard; ++syncs; return 0; }
/* Raising the window uncovers it when the test says it can be uncovered. */
static int raises, raise_uncovers;
int XRaiseWindow(Display *display, Window window)
{
    (void)display;
    assert(window == b.window && window);
    ++raises;
    if (raise_uncovers) {
        queue[queued].type = VisibilityNotify;
        queue[queued].xvisibility.state = VisibilityUnobscured;
        ++queued;
    }
    return 1;
}
/* Here a key's code is its symbol. */
KeySym XLookupKeysym(XKeyEvent *event, int index) { (void)index; return (KeySym)event->keycode; }
/* A resize would reach XGL; none of these events is one. */
void xgl_object_set(Xgl_object object, ...) { (void)object; assert(!"no XGL state is set here"); }
void xgl_object_get(Xgl_object object, int attribute, void *value)
{
    (void)object; (void)attribute; (void)value;
    assert(!"no XGL state is read here");
}
void xgl_context_flush(Xgl_ctx context, Xgl_flush_action action)
{
    (void)context; (void)action;
    assert(!"nothing is drawn here");
}
void xgl_window_raster_resize(Xgl_object raster) { (void)raster; assert(!"no resize is expected"); }

static void reset(void)
{
    memset(&b, 0, sizeof(b));
    b.display = (Display *)&display_token;
    b.window = 9; b.wm_delete = 77;
    memset(queue, 0, sizeof(queue));
    queued = taken = syncs = 0;
    raises = raise_uncovers = 0;
    shown_width = 320; shown_height = 240;
    now = 0;
}

static void keyed(KeySym key)
{
    queue[queued].type = KeyPress;
    queue[queued].xkey.keycode = (unsigned int)key;
    ++queued;
}
static void destroyed(Window window)
{
    queue[queued].type = DestroyNotify;
    queue[queued].xdestroywindow.event = window;
    queue[queued].xdestroywindow.window = window;
    ++queued;
}

int main(void)
{
    /* Three other visuals' windows went before this one was shown. */
    reset();
    destroyed(6); destroyed(7); destroyed(8);
    assert(wait_window(320, 240));
    assert(taken == 3 && b.window == 9 && !b.quit && !b.errors && !b.error[0]);
    assert(b.width == 320 && b.height == 240 && syncs == 1);
    /* Its own destruction still ends the wait. */
    reset();
    destroyed(6); destroyed(9);
    assert(!wait_window(320, 240));
    assert(b.quit && !b.window && strstr(b.error, "window destroyed while waiting for resize"));
    /* So does the window manager's request to close it. */
    reset();
    queue[0].type = ClientMessage; queue[0].xclient.data.l[0] = 77; queued = 1;
    assert(!wait_window(320, 240));
    assert(b.quit && b.window == 9 && strstr(b.error, "window closed while waiting for resize"));
    /* A window that never comes to the size asked for is given up on. */
    reset();
    shown_width = 300;
    assert(!wait_window(320, 240));
    assert(!b.quit && strstr(b.error, "not visible and unobscured within 5 seconds"));
    assert(strstr(b.error, "asked for 320x240, the window is 300x240, shown, not covered") && !raises);
    /* A window that grew under another is raised, once, and then serves. */
    reset();
    queue[0].type = VisibilityNotify; queue[0].xvisibility.state = VisibilityPartiallyObscured; queued = 1;
    raise_uncovers = 1;
    assert(wait_window(320, 240));
    assert(raises == 1 && !b.obscured && !b.errors && !b.error[0]);
    /* One that stays covered is given up on, and the message says so. */
    reset();
    queue[0].type = VisibilityNotify; queue[0].xvisibility.state = VisibilityPartiallyObscured; queued = 1;
    assert(!wait_window(320, 240));
    assert(raises == 1 && strstr(b.error, "the window is 320x240, shown, partly covered by another window"));
    /* The same holds once the run is under way. */
    reset();
    destroyed(6);
    (void)xb_backend_events();
    assert(taken == 1 && !b.quit && b.window == 9);
    destroyed(9);
    (void)xb_backend_events();
    assert(b.quit && !b.window);
    /* Letters typed wait for the demo, in order; other keys are not kept,
     * and in the benchmark's window no letter is. */
    reset();
    keyed(XK_a + ('p' - 'a')); keyed(0x31); keyed(XK_z);
    (void)xb_backend_events();
    assert(taken == 3 && !b.quit && !xb_backend_key());
    reset();
    b.demo = 1;
    keyed(XK_a + ('p' - 'a')); keyed(0x31); keyed(XK_z);
    (void)xb_backend_events();
    assert(taken == 3 && !b.quit && xb_backend_key() == 'p' && xb_backend_key() == 'z' && !xb_backend_key());
    puts("native window event tests passed (mock X queue; no X server or graphics)");
    return 0;
}
