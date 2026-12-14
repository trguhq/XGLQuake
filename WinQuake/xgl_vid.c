/*
Copyright (C) 1996-1997 Id Software, Inc.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

/* XGL window and input driver. Based on the Solaris X11 input conventions;
 * the software framebuffer and OpenGL drivers remain separate targets. */
#include "quakedef.h"
#include "xgl_version.h"
#include "xgl_render.h"
#include "xgl_backend.h"
#include "xgl_smp.h"
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <dlfcn.h>

viddef_t vid;
unsigned d_8to24table[256];
byte xgl_palette[768];
void (*vid_menudrawfn)(void);
void (*vid_menukeyfn)(int key);

static Display *xgl_display;
static Window xgl_window;
static Colormap xgl_colormap;
static Atom xgl_delete;
static Cursor xgl_cursor;
static int xgl_width, xgl_height, xgl_focused, xgl_grabbed, xgl_mouse;
/* Whether the keyboard is taken for the game now, and whether input has
 * been started and not shut down, which is when it may be. */
static int xgl_keys_grabbed, xgl_input;
static double xgl_keys_retry;
#define XGL_KEYS_RETRY .25
static int xgl_last_x, xgl_last_y;
/* X events read and not yet acted on, a key event's Quake key beside it, and
 * where the pointer was when the last of them was read. */
#define XGL_EVENT_QUEUE 64
static XEvent xgl_events[XGL_EVENT_QUEUE];
static int xgl_event_keys[XGL_EVENT_QUEUE];
static int xgl_event_head, xgl_event_count;
static int xgl_read_x, xgl_read_y;
static float xgl_mouse_x, xgl_mouse_y, xgl_old_x, xgl_old_y;
static cvar_t xgl_mouse_filter = {"m_filter", "0", true, false, 0, NULL};
/* xgl_keygrab 0 leaves the keyboard to the desktop while the game is played;
 * xgl_keylog 1 reports what is done with doubtful key releases and with the
 * keyboard's coming and going, on standard output. */
static cvar_t xgl_keygrab = {"xgl_keygrab", "1", false, false, 0, NULL};
static cvar_t xgl_keylog = {"xgl_keylog", "0", false, false, 0, NULL};
extern qboolean keydown[256];
extern void M_Menu_Options_f(void);
extern void M_Print(int x, int y, char *text);
extern void M_PrintWhite(int x, int y, char *text);
static const int xgl_modes[][2] = {{320,240}, {640,480}, {800,600}, {1024,768}};
static int xgl_menu_mode;

static void XGL_ReleaseKeys(int first, int last)
{
    int key;
    for (key = first; key <= last; ++key)
        if (keydown[key]) Key_Event(key, false);
}

static int XGL_Key(XKeyEvent *event)
{
    KeySym symbol;
    int key;
    /* Physical key identity must survive a Shift release before key-up. */
    symbol = XLookupKeysym(event, 0);
    switch (symbol) {
    case XK_Page_Up: case XK_KP_Page_Up: return K_PGUP;
    case XK_Page_Down: case XK_KP_Page_Down: return K_PGDN;
    case XK_Home: case XK_KP_Home: return K_HOME;
    case XK_End: case XK_KP_End: return K_END;
    case XK_Left: case XK_KP_Left: return K_LEFTARROW;
    case XK_Right: case XK_KP_Right: return K_RIGHTARROW;
    case XK_Up: case XK_KP_Up: return K_UPARROW;
    case XK_Down: case XK_KP_Down: return K_DOWNARROW;
    case XK_Escape: return K_ESCAPE;
    case XK_Return: case XK_KP_Enter: return K_ENTER;
    case XK_Tab: return K_TAB;
    case XK_BackSpace: case XK_Delete: case XK_KP_Delete: return K_BACKSPACE;
    case XK_Insert: case XK_KP_Insert: return K_INS;
    case XK_Pause: return K_PAUSE;
    case XK_Shift_L: case XK_Shift_R: return K_SHIFT;
    case XK_Control_L: case XK_Control_R: return K_CTRL;
    case XK_Alt_L: case XK_Alt_R: case XK_Meta_L: case XK_Meta_R: return K_ALT;
    case XK_F1: return K_F1; case XK_F2: return K_F2;
    case XK_F3: return K_F3; case XK_F4: return K_F4;
    case XK_F5: return K_F5; case XK_F6: return K_F6;
    case XK_F7: return K_F7; case XK_F8: return K_F8;
    case XK_F9: return K_F9; case XK_F10: return K_F10;
    case XK_F11: return K_F11; case XK_F12: return K_F12;
    case XK_F27: return K_HOME; case XK_F29: return K_PGUP;
    case XK_F33: return K_END; case XK_F35: return K_PGDN;
    default:
        key = symbol >= 32 && symbol < 127 ? (int)symbol : 0;
        /* Shift processing belongs to keys.c, including console text. */
        if (key >= 'A' && key <= 'Z') key += 'a' - 'A';
        return key;
    }
}

/* X repeats only the key pressed last, so a key that is held and was
 * wrongly released stays up until it is pressed again. Everything that
 * could release one wrongly is checked against the keyboard itself.
 *
 * Whether X has the key of this code down now. The answer comes after
 * every event X sent before it, so those are all waiting when it returns. */
static int XGL_KeycodeDown(unsigned int code)
{
    char map[32];
    memset(map, 0, sizeof(map));
    XQueryKeymap(xgl_display, map);
    return code < 256 && ((map[code >> 3] >> (code & 7)) & 1);
}

/* Whether a press of this key at another time than its release is among
 * the events waiting: the key was let go and pressed again. XCheckIfEvent
 * shows this each event and takes none, since it is never told yes. */
typedef struct { unsigned int keycode; Time time; int found; } xgl_press_t;
static Bool XGL_PressWaiting(Display *display, XEvent *event, XPointer arg)
{
    xgl_press_t *press = (xgl_press_t *)arg;
    (void)display;
    if (event->type == KeyPress && event->xkey.keycode == press->keycode &&
        event->xkey.time != press->time) press->found = 1;
    return False;
}

static const char *XGL_KeyName(int key)
{
    return key > 0 && key < 256 ? Key_KeynumToString(key) : "no game key";
}

static const char *XGL_EventName(int type)
{
    switch (type) {
    case 0: return "nothing";
    case KeyPress: return "a key press";
    case KeyRelease: return "a key release";
    case ButtonPress: case ButtonRelease: return "a mouse button";
    case MotionNotify: return "mouse motion";
    case FocusIn: return "focus in";
    case FocusOut: return "focus out";
    default: return "another event";
    }
}

/* A release that its own press does not follow at once is believed only
 * when X has the key up, or when the key has been pressed again since. A
 * held key's repeat can lose its press, to a window manager whose key
 * combination it completes for one, and the release left over would stop
 * the key for good. The press may also only not have arrived yet. */
static int XGL_ReleaseIsReal(XKeyEvent *event, int following)
{
    xgl_press_t press;
    XEvent unused;
    const char *verdict;
    int real;
    if (!XGL_KeycodeDown(event->keycode)) {
        real = 1;
        verdict = "believed, X has the key up";
    } else {
        press.keycode = event->keycode;
        press.time = event->time;
        press.found = 0;
        XCheckIfEvent(xgl_display, &unused, XGL_PressWaiting, (XPointer)&press);
        real = press.found;
        verdict = real ? "believed, the key was pressed again after it" :
                         "not believed, X has the key down";
    }
    if (xgl_keylog.value)
        Sys_Printf("XGL keys %.3f: release of %s (code %u) %s; %s followed\n",
                   realtime, XGL_KeyName(XGL_Key(event)), event->keycode,
                   verdict, XGL_EventName(following));
    return real;
}

/* The keys held now, by their numbers in the game: read when the keyboard
 * comes back from whatever had it, where it is known which were let go and
 * which are still held. */
static byte xgl_keys_held[256];
static void XGL_NoteKeysHeld(void)
{
    XKeyEvent event;
    char map[32];
    unsigned int code;
    int key;
    memset(map, 0, sizeof(map));
    XQueryKeymap(xgl_display, map);
    memset(xgl_keys_held, 0, sizeof(xgl_keys_held));
    memset(&event, 0, sizeof(event));
    event.display = xgl_display;
    for (code = 8; code < 256; ++code) {
        if (!((map[code >> 3] >> (code & 7)) & 1)) continue;
        event.keycode = code;
        key = XGL_Key(&event);
        if (key > 0 && key < 256) xgl_keys_held[key] = 1;
    }
}

/* The keyboard is back. A key let go meanwhile sent its release elsewhere
 * and is let go here. A key still held that the game has up, because its
 * release was believed or the keys were cleared when the focus went, is
 * pressed again if it is bound to an action that lasts while it is held
 * (+forward and the like), and only where a press would reach that
 * binding. X will not repeat it unless it was the key pressed last. The
 * mouse buttons are not the keyboard's keys. */
static void XGL_KeysBack(void)
{
    int key, play;
    play = key_dest == key_game && !con_forcedup && !cls.demoplayback;
    for (key = 1; key < 256; ++key) {
        if (key >= K_MOUSE1 && key <= K_MWHEELDOWN) continue;
        if (keydown[key] && !xgl_keys_held[key]) {
            if (xgl_keylog.value)
                Sys_Printf("XGL keys %.3f: %s was let go meanwhile\n",
                           realtime, XGL_KeyName(key));
            Key_Event(key, false);
        } else if (!keydown[key] && xgl_keys_held[key] && play &&
                   keybindings[key] && keybindings[key][0] == '+') {
            if (xgl_keylog.value)
                Sys_Printf("XGL keys %.3f: %s is still held, pressed again\n",
                           realtime, XGL_KeyName(key));
            Key_Event(key, true);
        }
    }
}

void IN_ClearStates(void)
{
    xgl_mouse_x = xgl_mouse_y = xgl_old_x = xgl_old_y = 0;
}

/* Every Xlib call below, from the first frame on, is made while the buffer
 * switch is not on its thread inside XGL (xgl_backend.h): the display
 * connection is XGL's as well.
 *
 * While the game is played the pointer is taken for it, and the keyboard
 * as well, so that a key combination of the desktop's cannot take a key
 * press away from it. Both are given back in the menu, the console, a
 * pause and when the focus goes. */
static void XGL_GrabMouse(void)
{
    int play, keys, wanted;
    if (!xgl_display || !xgl_window) return;
    play = xgl_focused && key_dest == key_game && !cl.paused;
    keys = play && xgl_input && xgl_keygrab.value != 0;
    /* Something else may have the keyboard for the moment. Asking costs a
     * wait for X and for the buffer switch, so it is not done every frame. */
    if (keys && !xgl_keys_grabbed && realtime < xgl_keys_retry) keys = 0;
    wanted = play && xgl_mouse;
    if (wanted == xgl_grabbed && keys == xgl_keys_grabbed) return;
    XGLB_SwitchFinish();
    if (keys && !xgl_keys_grabbed) {
        xgl_keys_grabbed = XGrabKeyboard(xgl_display, xgl_window, True,
                               GrabModeAsync, GrabModeAsync, CurrentTime) == GrabSuccess;
        if (!xgl_keys_grabbed) xgl_keys_retry = realtime + XGL_KEYS_RETRY;
        if (xgl_keylog.value)
            Sys_Printf("XGL keys %.3f: keyboard %s\n", realtime,
                       xgl_keys_grabbed ? "taken for the game" : "not given, asked again shortly");
    } else if (!keys && xgl_keys_grabbed) {
        XUngrabKeyboard(xgl_display, CurrentTime);
        xgl_keys_grabbed = 0;
        if (xgl_keylog.value)
            Sys_Printf("XGL keys %.3f: keyboard given back\n", realtime);
    }
    if (wanted && !xgl_grabbed) {
        IN_ClearStates();
        if (XGrabPointer(xgl_display, xgl_window, True,
                ButtonPressMask | ButtonReleaseMask | PointerMotionMask,
                GrabModeAsync, GrabModeAsync, xgl_window, xgl_cursor,
                CurrentTime) == GrabSuccess) {
            xgl_grabbed = 1;
            xgl_last_x = xgl_read_x = xgl_width / 2;
            xgl_last_y = xgl_read_y = xgl_height / 2;
            XWarpPointer(xgl_display, None, xgl_window, 0, 0, 0, 0,
                         xgl_last_x, xgl_last_y);
        }
    } else if (!wanted && xgl_grabbed) {
        IN_ClearStates();
        XGL_ReleaseKeys(K_MOUSE1, K_MOUSE3);
        XUngrabPointer(xgl_display, CurrentTime);
        xgl_grabbed = 0;
    }
    XFlush(xgl_display);
}

static void XGL_LogFocus(const char *way, XEvent *event)
{
    static const char *const modes[] = {"normal", "grab", "ungrab", "while grabbed"};
    int mode = event->xfocus.mode;
    if (!xgl_keylog.value) return;
    Sys_Printf("XGL keys %.3f: focus %s, %s, detail %d\n", realtime, way,
               mode >= 0 && mode < 4 ? modes[mode] : "unknown", event->xfocus.detail);
}

/* Take in the X events that have arrived, without acting on them: this is
 * the part that calls Xlib. Sys_SendKeyEvents acts on them, at once or, when
 * the backend read them before a buffer switch, at the next frame's start.
 * Keys are translated here, and the pointer is put back at the center of
 * the window here: the entry of type 0 tells the other part that it was. */
void XGL_ReadInput(void)
{
    XEvent event, next;
    int following;
    if (!xgl_display) return;
    if (xgl_event_head == xgl_event_count) xgl_event_head = xgl_event_count = 0;
    while (xgl_event_count < XGL_EVENT_QUEUE - 1 && XPending(xgl_display)) {
        XNextEvent(xgl_display, &event);
        xgl_event_keys[xgl_event_count] = 0;
        switch (event.type) {
        case KeyRelease:
            /* X11 autorepeat sends a release immediately followed by a
             * press, and that release is dropped. Whatever else follows a
             * release, or nothing, it is checked before it is believed. */
            following = 0;
            if (XPending(xgl_display)) {
                XPeekEvent(xgl_display, &next);
                if (next.type == KeyPress && next.xkey.time == event.xkey.time &&
                    next.xkey.keycode == event.xkey.keycode) continue;
                following = next.type;
            }
            if (!XGL_ReleaseIsReal(&event.xkey, following)) continue;
            xgl_event_keys[xgl_event_count] = XGL_Key(&event.xkey);
            break;
        case FocusIn:
            /* The keyboard is back: from a window manager that took it for
             * a key combination, from another window, or from nowhere, as
             * when the game itself takes or gives back the keyboard. */
            XGL_NoteKeysHeld();
            XGL_LogFocus("in", &event);
            break;
        case FocusOut:
            XGL_LogFocus("out", &event);
            break;
        case KeyPress:
            xgl_event_keys[xgl_event_count] = XGL_Key(&event.xkey);
            break;
        case MotionNotify:
            xgl_read_x = event.xmotion.x;
            xgl_read_y = event.xmotion.y;
            break;
        default: break;
        }
        xgl_events[xgl_event_count++] = event;
    }
    if (xgl_grabbed && xgl_window &&
        (xgl_read_x != xgl_width / 2 || xgl_read_y != xgl_height / 2)) {
        xgl_read_x = xgl_width / 2; xgl_read_y = xgl_height / 2;
        XWarpPointer(xgl_display, None, xgl_window, 0, 0, 0, 0, xgl_read_x, xgl_read_y);
        XFlush(xgl_display);
        xgl_event_keys[xgl_event_count] = 0;
        xgl_events[xgl_event_count++].type = 0;
    }
}

void Sys_SendKeyEvents(void)
{
    XEvent event;
    int key, button, width, height, more;
    if (!xgl_display) return;
  do {
    /* While the switch thread is inside XGL, what the backend read before
     * it handed the switch over is all there is. Otherwise everything that
     * has arrived is read, a queue's worth at a time. */
    more = !XGLB_SwitchBusy();
    if (more) {
        XGL_ReadInput();
        more = xgl_event_count >= XGL_EVENT_QUEUE - 1;
    }
    while (xgl_event_head < xgl_event_count) {
        key = xgl_event_keys[xgl_event_head];
        event = xgl_events[xgl_event_head++];
        switch (event.type) {
        case 0:
            xgl_last_x = xgl_width / 2; xgl_last_y = xgl_height / 2;
            break;
        case KeyRelease:
            if (key) Key_Event(key, false);
            break;
        case KeyPress:
            if (key) Key_Event(key, true);
            break;
        case ButtonPress: case ButtonRelease:
            button = event.xbutton.button;
            key = button == 1 ? K_MOUSE1 : button == 2 ? K_MOUSE3 :
                  button == 3 ? K_MOUSE2 : button == 4 ? K_MWHEELUP :
                  button == 5 ? K_MWHEELDOWN : 0;
            if (key) Key_Event(key, event.type == ButtonPress);
            break;
        case MotionNotify:
            if (xgl_grabbed) {
                xgl_mouse_x += event.xmotion.x - xgl_last_x;
                xgl_mouse_y += event.xmotion.y - xgl_last_y;
                xgl_last_x = event.xmotion.x;
                xgl_last_y = event.xmotion.y;
            }
            break;
        case FocusIn:
            xgl_focused = 1;
            XGL_KeysBack();
            break;
        case FocusOut:
            /* A window manager that takes the keyboard for a moment, for a
             * key combination of its own, has not taken the focus: the keys
             * held stay held, and FocusIn above sees to those let go. Nor
             * has the focus gone when the game takes the keyboard or gives
             * it back, which X reports where the window manager keeps the
             * focus on a window around this one. A focus that does go while
             * the keyboard is taken is reported as such. */
            if (event.xfocus.mode == NotifyGrab ||
                event.xfocus.mode == NotifyUngrab) break;
            xgl_focused = 0;
            XGL_ReleaseKeys(0, 255);
            Key_ClearStates();
            IN_ClearStates();
            break;
        case MapNotify:
            Sbar_Changed();
            break;
        case ConfigureNotify:
            /* A status bar left in place lives in both window buffers, and
             * the hidden one need not follow a window that only moved. */
            Sbar_Changed();
            width = event.xconfigure.width;
            height = event.xconfigure.height;
            /* Window-manager size hints are advisory. Keep the engine's
             * console and view arithmetic within its supported dimensions. */
            if (width < 320 || height < 200 || width > 4096 || height > 4096) {
                width = width < 320 ? 320 : (width > 4096 ? 4096 : width);
                height = height < 200 ? 200 : (height > 4096 ? 4096 : height);
                XGLB_SwitchFinish();
                XResizeWindow(xgl_display, xgl_window, width, height);
                XSync(xgl_display, False);
            }
            if (width != xgl_width || height != xgl_height) {
                if (width < 1 || height < 1) break;
                xgl_width = width; xgl_height = height;
                vid.width = vid.conwidth = width;
                vid.height = vid.conheight = height;
                vid.aspect = ((float)height / width) * (320.0f / 240.0f);
                vid.recalc_refdef = 1;
                XGLB_Resize(width, height);
                Con_CheckResize();
                IN_ClearStates();
            }
            break;
        case Expose:
            Sbar_Changed();
            break;
        case ClientMessage:
            if ((Atom)event.xclient.data.l[0] == xgl_delete)
                Cbuf_AddText("quit\n");
            break;
        case DestroyNotify:
            xgl_window = 0;
            Sys_Quit();
            return;
        default: break;
        }
    }
  } while (more);
    XGL_GrabMouse();
}

void IN_Init(void)
{
    Cvar_RegisterVariable(&xgl_mouse_filter);
    Cvar_RegisterVariable(&xgl_keygrab);
    Cvar_RegisterVariable(&xgl_keylog);
    xgl_mouse = COM_CheckParm("-nomouse") == 0;
    xgl_input = 1;
    IN_ClearStates();
}

void IN_Shutdown(void)
{
    xgl_mouse = 0;
    xgl_input = 0;
    XGL_GrabMouse();
    IN_ClearStates();
}

void IN_Commands(void) { XGL_GrabMouse(); }

void IN_Move(usercmd_t *cmd)
{
    float mx, my;
    if (!xgl_grabbed) { IN_ClearStates(); return; }
    mx = xgl_mouse_x; my = xgl_mouse_y;
    if (xgl_mouse_filter.value) {
        mx = (mx + xgl_old_x) * .5f;
        my = (my + xgl_old_y) * .5f;
    }
    xgl_old_x = xgl_mouse_x; xgl_old_y = xgl_mouse_y;
    xgl_mouse_x = xgl_mouse_y = 0;
    mx *= sensitivity.value; my *= sensitivity.value;
    if ((in_strafe.state & 1) || (lookstrafe.value && (in_mlook.state & 1)))
        cmd->sidemove += m_side.value * mx;
    else cl.viewangles[YAW] -= m_yaw.value * mx;
    if (in_mlook.state & 1) V_StopPitchDrift();
    if ((in_mlook.state & 1) && !(in_strafe.state & 1)) {
        cl.viewangles[PITCH] += m_pitch.value * my;
        if (cl.viewangles[PITCH] > 80) cl.viewangles[PITCH] = 80;
        if (cl.viewangles[PITCH] < -70) cl.viewangles[PITCH] = -70;
    } else if ((in_strafe.state & 1) && noclip_anglehack)
        cmd->upmove -= m_forward.value * my;
    else cmd->forwardmove -= m_forward.value * my;
}

void VID_SetPalette(unsigned char *palette)
{
    unsigned i, r, g, b;
    memcpy(xgl_palette, palette, sizeof(xgl_palette));
    for (i = 0; i < 256; ++i) {
        r = palette[i * 3]; g = palette[i * 3 + 1]; b = palette[i * 3 + 2];
        d_8to24table[i] = r | (g << 8) | (b << 16) | 0xff000000U;
    }
    d_8to24table[255] &= 0x00ffffffU;
}

void VID_ShiftPalette(unsigned char *palette)
{
    /* TrueColor has no writable palette. XGL_PolyBlend applies the engine's
     * cshifts; keep texture indices based on the original game palette. */
    (void)palette;
}

static int XGL_ArgumentSize(const char *name, int fallback)
{
    int index, value;
    index = COM_CheckParm((char *)name);
    if (!index) return fallback;
    if (index + 1 >= com_argc) Sys_Error("%s needs a value", name);
    value = Q_atoi(com_argv[index + 1]);
    if (value < 200 || value > 4096) Sys_Error("%s must be between 200 and 4096", name);
    return value;
}

static void XGL_VideoMenuDraw(void)
{
    char text[64];
    int i;
    M_PrintWhite(80, 32, "XGL VIDEO MODES");
    for (i = 0; i < 4; ++i) {
        sprintf(text, "%c %d x %d", i == xgl_menu_mode ? '>' : ' ',
                xgl_modes[i][0], xgl_modes[i][1]);
        M_Print(80, 56 + i * 16, text);
    }
    M_PrintWhite(48, 144, "Enter: apply   Escape: back");
}

static void XGL_VideoMenuKey(int key)
{
    if (key == K_ESCAPE) M_Menu_Options_f();
    else if (key == K_UPARROW) xgl_menu_mode = (xgl_menu_mode + 3) % 4;
    else if (key == K_DOWNARROW) xgl_menu_mode = (xgl_menu_mode + 1) % 4;
    else if (key == K_ENTER && xgl_display) {
        XGLB_SwitchFinish();
        XResizeWindow(xgl_display, xgl_window,
                       xgl_modes[xgl_menu_mode][0], xgl_modes[xgl_menu_mode][1]);
        /* A window that grows may come out under another: keep it in front. */
        XRaiseWindow(xgl_display, xgl_window);
        XFlush(xgl_display);
    }
}

/* The 24-bit TrueColor visual to draw in. Some boards, the Creator3D and
 * Elite3D among them, have two or more: one whose pixels the hardware
 * corrects for the monitor's gamma, called linear, and one it does not.
 * Quake's own gamma is applied to every color sent, so the uncorrected one
 * is wanted; in the other the picture would be corrected twice. The X
 * protocol cannot tell them apart. Solaris can, through a routine of its
 * Xmu library, which is looked for when the program runs so that a system
 * without it is none the worse. With one such visual, as on the ZX, or
 * without the routine, the first is taken, as it always was. */
static int XGL_ChooseVisual (int screen, XVisualInfo *chosen)
{
    static const char *const libraries[] = {"libXmu.so.4", "libXmu.so"};
    typedef int (*gamma_routine)(Display *, int, Visual *, double *);
    XVisualInfo wanted, *list;
    gamma_routine routine;
    void *library;
    double gamma;
    int count, i, pick, found;
    memset(&wanted, 0, sizeof(wanted));
    wanted.screen = screen; wanted.depth = 24; wanted.class = TrueColor;
    list = XGetVisualInfo(xgl_display, VisualScreenMask | VisualDepthMask | VisualClassMask, &wanted, &count);
    if (!list || count < 1) {
        if (list) XFree(list);
        return 0;
    }
    pick = 0;
    if (count > 1) {
        routine = NULL; library = NULL;
        for (i = 0; i < 2 && !routine; ++i) {
            library = dlopen(libraries[i], RTLD_LAZY);
            if (library) routine = (gamma_routine)dlsym(library, "XSolarisGetVisualGamma");
        }
        if (routine) {
            /* A corrected visual is called linear: its response is taken to
             * be reported as a gamma of one, and an uncorrected visual's as
             * the monitor's own, about 2.2. That has not been seen on a
             * board, so what each visual reports is printed, and among
             * visuals that report differently the one farthest from one is
             * used; should a first run show the numbers to mean the
             * opposite, -visualid chooses. Visuals that all report alike
             * cannot be told apart. */
            double best = 0, low = 0, high = 0;
            found = 0;
            for (i = 0; i < count; ++i) {
                gamma = 0;
                if (routine(xgl_display, screen, list[i].visual, &gamma) != 0) continue; /* Not Success. */
                Con_SafePrintf("XGL: 24-bit TrueColor visual 0x%lx reports gamma %.2f\n",
                               (unsigned long)list[i].visualid, gamma);
                if (!found || gamma < low) low = gamma;
                if (!found || gamma > high) high = gamma;
                if (!found || fabs(gamma - 1.0) > fabs(best - 1.0)) { best = gamma; pick = i; }
                found = 1;
            }
            if (!found || high - low < .05) pick = 0;
            Con_SafePrintf(found && high - low >= .05 ?
                "XGL: %d such visuals; using 0x%lx, taken to be the one without hardware gamma\n" :
                "XGL: %d such visuals that cannot be told apart; using the first, 0x%lx\n",
                count, (unsigned long)list[pick].visualid);
        } else
            Con_SafePrintf("XGL: %d 24-bit TrueColor visuals and no way to tell them apart; using the first, 0x%lx\n",
                           count, (unsigned long)list[0].visualid);
    }
    *chosen = list[pick];
    XFree(list);
    return 1;
}

void VID_Init(unsigned char *palette)
{
    XVisualInfo visual, requested, *matches;
    XSetWindowAttributes attributes;
    XSizeHints hints;
    XColor color;
    Pixmap bitmap;
    XEvent event;
    char empty = 0;
    char *display_name;
    int screen, index, match_count;
    xgl_width = XGL_ArgumentSize("-width", 320);
    xgl_height = XGL_ArgumentSize("-height", 240);
    index = COM_CheckParm("-winsize");
    if (index) {
        if (index + 2 >= com_argc) Sys_Error("-winsize needs width and height");
        xgl_width = Q_atoi(com_argv[index + 1]);
        xgl_height = Q_atoi(com_argv[index + 2]);
        if (xgl_width < 320 || xgl_width > 4096 || xgl_height < 200 || xgl_height > 4096)
            Sys_Error("XGL window dimensions must be 320..4096 by 200..4096");
    }
    if (xgl_width < 320) Sys_Error("XGL requires at least 320 pixels of width");
    display_name = NULL;
    index = COM_CheckParm("-display");
    if (index && index + 1 < com_argc) display_name = com_argv[index + 1];
    xgl_display = XOpenDisplay(display_name);
    if (!xgl_display) Sys_Error("XGL: cannot open X display");
    screen = DefaultScreen(xgl_display);
    index = COM_CheckParm("-visualid");
    if (index) {
        if (index + 1 >= com_argc) Sys_Error("-visualid needs an X visual ID");
        memset(&requested, 0, sizeof(requested));
        requested.visualid = strtoul(com_argv[index + 1], NULL, 0);
        requested.screen = screen;
        matches = XGetVisualInfo(xgl_display, VisualIDMask | VisualScreenMask, &requested, &match_count);
        if (!matches || match_count < 1) Sys_Error("XGL: requested visual not found");
        visual = matches[0];
        XFree(matches);
        if (visual.depth != 24 || visual.class != TrueColor)
            Sys_Error("XGL: requested visual must be 24-bit TrueColor");
    } else if (!XGL_ChooseVisual(screen, &visual))
        Sys_Error("XGL: a 24-bit TrueColor visual is required");
    xgl_colormap = XCreateColormap(xgl_display, RootWindow(xgl_display, screen), visual.visual, AllocNone);
    memset(&attributes, 0, sizeof(attributes));
    attributes.colormap = xgl_colormap;
    attributes.border_pixel = attributes.background_pixel = 0;
    attributes.event_mask = KeyPressMask | KeyReleaseMask | ButtonPressMask |
        ButtonReleaseMask | PointerMotionMask | FocusChangeMask | ExposureMask | StructureNotifyMask;
    xgl_window = XCreateWindow(xgl_display, RootWindow(xgl_display, screen), 0, 0,
        xgl_width, xgl_height, 0, visual.depth, InputOutput, visual.visual,
        CWColormap | CWBorderPixel | CWBackPixel | CWEventMask, &attributes);
    if (!xgl_window) Sys_Error("XGL: cannot create window");
    XStoreName(xgl_display, xgl_window, "XGLQuake");
    memset(&hints, 0, sizeof(hints));
    hints.flags = PMinSize | PMaxSize;
    hints.min_width = 320; hints.min_height = 200;
    hints.max_width = hints.max_height = 4096;
    XSetWMNormalHints(xgl_display, xgl_window, &hints);
    xgl_delete = XInternAtom(xgl_display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(xgl_display, xgl_window, &xgl_delete, 1);
    bitmap = XCreateBitmapFromData(xgl_display, xgl_window, &empty, 1, 1);
    memset(&color, 0, sizeof(color));
    if (bitmap) {
        xgl_cursor = XCreatePixmapCursor(xgl_display, bitmap, bitmap, &color, &color, 0, 0);
        XFreePixmap(xgl_display, bitmap);
    }
    XMapWindow(xgl_display, xgl_window);
    do { XWindowEvent(xgl_display, xgl_window, StructureNotifyMask, &event); }
    while (event.type != MapNotify);
    XSync(xgl_display, False);
    memset(&vid, 0, sizeof(vid));
    vid.width = vid.conwidth = xgl_width;
    vid.height = vid.conheight = xgl_height;
    vid.aspect = ((float)xgl_height / xgl_width) * (320.0f / 240.0f);
    vid.colormap = host_colormap;
    vid.fullbright = 256 - LittleLong(*((int *)vid.colormap + 2048));
    vid.numpages = 2;
    vid.recalc_refdef = 1;
    vid_menudrawfn = XGL_VideoMenuDraw;
    vid_menukeyfn = XGL_VideoMenuKey;
    VID_SetPalette(palette);
    XGLB_Init(xgl_display, xgl_window, xgl_width, xgl_height);
    Con_Printf("XGLQuake " XGL_VERSION ": %dx%d TrueColor window; native text/geometry UI\n", xgl_width, xgl_height);
}

void VID_Shutdown(void)
{
    XGL_SMPShutdown();
    IN_Shutdown();
    XGLB_Shutdown();
    XGL_WorldShutdown();
    XGL_EntitiesShutdown();
    XGL_TextureShutdown();
    if (!xgl_display) return;
    if (xgl_cursor) XFreeCursor(xgl_display, xgl_cursor);
    if (xgl_window) XDestroyWindow(xgl_display, xgl_window);
    if (xgl_colormap) XFreeColormap(xgl_display, xgl_colormap);
    XCloseDisplay(xgl_display);
    xgl_display = NULL; xgl_window = 0; xgl_cursor = 0; xgl_colormap = 0;
}

void VID_SetDefaultMode(void) { }
void VID_HandlePause(qboolean pause) { (void)pause; XGL_GrabMouse(); }
