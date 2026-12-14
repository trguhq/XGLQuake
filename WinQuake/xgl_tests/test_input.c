/* Host-only event/command adapter tests. X11 calls are queued test doubles;
 * this does not connect to a display or validate the native Xlib ABI. */
#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include "../xgl_vid.c"

client_state_t cl;
client_static_t cls;
keydest_t key_dest;
qboolean con_forcedup;
char *keybindings[256];
double realtime;
qboolean keydown[256], noclip_anglehack;
kbutton_t in_mlook, in_strafe;
cvar_t sensitivity, lookstrafe, m_pitch, m_yaw, m_forward, m_side;

static int display_token;
static XEvent queue[512];
static int queue_count, queue_read;
static KeySym symbols[256];
static struct { int key, down; } keys[256];
static int key_count_test, held_forward, held_attack, held_shift;
static int grabs, ungrabs, warps, flushes, grab_result, key_clears;
static int key_grabs, key_ungrabs, key_grab_result, event_scans;
/* What xgl_keylog printed. */
static char log_text[4096];
static int log_lines;
void Sys_Printf(char *format, ...)
{
    va_list arguments;
    size_t used;
    used=strlen(log_text);
    assert(used+256<sizeof(log_text));
    va_start(arguments,format);
    vsprintf(log_text+used,format,arguments);
    va_end(arguments);
    assert(strlen(log_text)<sizeof(log_text));
    ++log_lines;
}
char *Key_KeynumToString(int key)
{
    static char name[2];
    assert(key>0 && key<256);
    if(key==K_SHIFT) return "SHIFT";
    if(key==K_UPARROW) return "UPARROW";
    name[0]=(char)key;
    return name;
}
static int pitch_stops, resize_calls, requested_width, requested_height;
static int backend_resizes, status_redraws, console_resizes;
/* The buffer switch thread as the window code sees it. No Xlib call may be
 * made while it is busy. */
static int switch_busy_test, switch_finishes;
int XGLB_SwitchBusy(void) { return switch_busy_test; }
void XGLB_SwitchFinish(void) { ++switch_finishes; switch_busy_test=0; }

KeySym XLookupKeysym(XKeyEvent *event, int index)
{ assert(!switch_busy_test);
    assert(index==0 && event->keycode<256);
    return symbols[event->keycode];
}

/* Reproduce shifted printable lookup too: using this for physical key IDs
 * must fail the digit-release test, as it did in the original adapter. */
int XLookupString(XKeyEvent *event, char *text, int size, KeySym *symbol,
                   XComposeStatus *compose)
{
    int character;
    (void)compose;
    *symbol=symbols[event->keycode];
    character=(int)*symbol;
    if(character<32 || character>126 || !size) return 0;
    if(event->state & 1U) {
        if(character=='1') character='!';
        else if(character=='[') character='{';
        else if(character>='a' && character<='z') character+='A'-'a';
    }
    text[0]=(char)character;
    return 1;
}

/* The keyboard as X would report it: one bit for each key code held. */
static char held_codes[32];
static int keymap_queries;
static void hold_code(unsigned int code, int down)
{
    if(down) held_codes[code>>3]|=(char)(1<<(code&7));
    else held_codes[code>>3]&=(char)~(1<<(code&7));
}
int XQueryKeymap(Display *display, char map[32])
{ assert(!switch_busy_test);
    assert(display==xgl_display);
    memcpy(map,held_codes,32);
    ++keymap_queries;
    return 0;
}

int XPending(Display *display)
{ assert(!switch_busy_test);
    assert(display==xgl_display);
    return queue_count-queue_read;
}
int XNextEvent(Display *display, XEvent *event)
{ assert(!switch_busy_test);
    assert(display==xgl_display && queue_read<queue_count);
    *event=queue[queue_read++];
    return 0;
}
int XPeekEvent(Display *display, XEvent *event)
{ assert(!switch_busy_test);
    assert(display==xgl_display && queue_read<queue_count);
    *event=queue[queue_read];
    return 0;
}
/* Shown every event waiting and allowed to take none. */
Bool XCheckIfEvent(Display *display, XEvent *event,
                   Bool (*wanted)(Display *, XEvent *, XPointer), XPointer argument)
{ assert(!switch_busy_test);
    int i;
    assert(display==xgl_display && event);
    for(i=queue_read;i<queue_count;++i)
        assert(!wanted(display,&queue[i],argument));
    ++event_scans;
    return False;
}
int XGrabKeyboard(Display *display, Window window, Bool owner,
                  int pointer_mode, int keyboard_mode, Time time)
{ assert(!switch_busy_test);
    assert(display==xgl_display && window==xgl_window && owner==True);
    assert(pointer_mode==GrabModeAsync && keyboard_mode==GrabModeAsync);
    (void)time;
    ++key_grabs;
    return key_grab_result;
}
int XUngrabKeyboard(Display *display, Time time)
{ assert(!switch_busy_test);
    assert(display==xgl_display);
    (void)time;
    ++key_ungrabs;
    return 0;
}
int XGrabPointer(Display *display, Window window, Bool owner,
                   unsigned int mask, int pointer_mode, int keyboard_mode,
                   Window confine, Cursor cursor, Time time)
{ assert(!switch_busy_test);
    assert(display==xgl_display && window==xgl_window && confine==xgl_window);
    assert(owner==True && (mask & PointerMotionMask));
    assert(pointer_mode==GrabModeAsync && keyboard_mode==GrabModeAsync);
    (void)cursor; (void)time;
    ++grabs;
    return grab_result;
}
int XUngrabPointer(Display *display, Time time)
{ assert(!switch_busy_test);
    assert(display==xgl_display);
    (void)time;
    ++ungrabs;
    return 0;
}
int XWarpPointer(Display *display, Window source, Window destination,
                  int sx, int sy, unsigned int sw, unsigned int sh, int x, int y)
{ assert(!switch_busy_test);
    assert(display==xgl_display && source==None && destination==xgl_window);
    assert(x==xgl_width/2 && y==xgl_height/2);
    (void)sx; (void)sy; (void)sw; (void)sh;
    ++warps;
    return 0;
}
int XFlush(Display *display) { assert(!switch_busy_test); assert(display==xgl_display); ++flushes; return 0; }
int XSync(Display *display, Bool discard)
{ assert(!switch_busy_test);
    assert(display==xgl_display && !discard);
    return 0;
}
/* The window is raised after it is asked to take its new size, not before. */
static int raise_calls, raised_after_resize;
int XRaiseWindow(Display *display, Window window)
{ assert(!switch_busy_test);
    assert(display==xgl_display && window==xgl_window);
    ++raise_calls;
    raised_after_resize = resize_calls;
    return 0;
}
int XResizeWindow(Display *display, Window window, unsigned int width, unsigned int height)
{ assert(!switch_busy_test);
    assert(display==xgl_display && window==xgl_window);
    ++resize_calls;
    requested_width=(int)width;
    requested_height=(int)height;
    return 0;
}

void Key_Event(int key, qboolean down)
{
    assert(key>=0 && key<256 && key_count_test<256);
    keys[key_count_test].key=key;
    keys[key_count_test++].down=down;
    keydown[key]=down;
    if(key=='w') held_forward=down;
    if(key==K_MOUSE1) held_attack=down;
    if(key==K_SHIFT) held_shift=down;
}
void Key_ClearStates(void)
{
    /* Match keys.c: clearing this array does not release +commands. */
    memset(keydown,0,sizeof(keydown));
    ++key_clears;
}
void V_StopPitchDrift(void) { ++pitch_stops; }
void Sbar_Changed(void) { ++status_redraws; }
void Con_CheckResize(void) { ++console_resizes; }
void XGLB_Resize(int width, int height)
{
    assert(width==(int)vid.width && height==(int)vid.height);
    ++backend_resizes;
}
void Cbuf_AddText(char *text) { assert(!strcmp(text,"quit\n")); }
void Sys_Quit(void) { assert(!"unexpected quit"); abort(); }

static XEvent *event_slot(int type)
{
    XEvent *event;
    assert(queue_count<512);
    event=&queue[queue_count++];
    memset(event,0,sizeof(*event));
    event->type=type;
    return event;
}
static void key_event(int type, unsigned int code, unsigned int state)
{
    XEvent *event;
    event=event_slot(type);
    event->xkey.keycode=code;
    event->xkey.state=state;
    event->xkey.time=(Time)queue_count;
}
static void button_event(int type, unsigned int button)
{
    event_slot(type)->xbutton.button=button;
}
static void motion_event(int x, int y)
{
    XEvent *event;
    event=event_slot(MotionNotify);
    event->xmotion.x=x;
    event->xmotion.y=y;
}
static int releases(int key)
{
    int i,count;
    count=0;
    for(i=0;i<key_count_test;++i)
        if(keys[i].key==key && !keys[i].down) ++count;
    return count;
}

static void reset_test(void)
{
    memset(&cl,0,sizeof(cl));
    memset(&vid,0,sizeof(vid));
    memset(keydown,0,sizeof(keydown));
    memset(symbols,0,sizeof(symbols));
    memset(keys,0,sizeof(keys));
    xgl_display=(Display *)&display_token;
    xgl_window=1;
    xgl_width=320; xgl_height=240;
    vid.width=vid.conwidth=320;
    vid.height=vid.conheight=240;
    xgl_mouse=xgl_focused=xgl_input=1;
    xgl_grabbed=xgl_keys_grabbed=0;
    xgl_keys_retry=realtime=0;
    xgl_keygrab.value=1; xgl_keylog.value=0;
    memset(&cls,0,sizeof(cls));
    con_forcedup=false;
    memset(keybindings,0,sizeof(keybindings));
    keybindings['w']="+forward"; keybindings[K_SHIFT]="+speed";
    keybindings['1']="impulse 1"; keybindings['[']="+left";
    key_grabs=key_ungrabs=event_scans=log_lines=0;
    key_grab_result=GrabSuccess;
    log_text[0]=0;
    xgl_last_x=160; xgl_last_y=120;
    xgl_read_x=160; xgl_read_y=120;
    xgl_event_head=xgl_event_count=0;
    switch_busy_test=switch_finishes=0;
    key_dest=key_game;
    in_strafe.state=in_mlook.state=0;
    noclip_anglehack=false;
    sensitivity.value=2;
    m_pitch.value=.5f; m_yaw.value=.25f;
    m_forward.value=3; m_side.value=4;
    lookstrafe.value=xgl_mouse_filter.value=0;
    IN_ClearStates();
    queue_count=queue_read=key_count_test=0;
    held_forward=held_attack=held_shift=0;
    grabs=ungrabs=warps=flushes=key_clears=0;
    pitch_stops=resize_calls=backend_resizes=status_redraws=console_resizes=0;
    requested_width=requested_height=0;
    grab_result=GrabSuccess;
    memset(held_codes,0,sizeof(held_codes));
    keymap_queries=0;
    symbols[10]=XK_Shift_L;
    symbols[20]='1'; symbols[21]='w'; symbols[22]='[';
}

static void test_shift_identity(void)
{
    int code;
    for(code=20;code<=22;code+=2) {
        reset_test();
        key_dest=key_console;
        key_event(KeyPress,10,0);
        key_event(KeyPress,(unsigned int)code,1);
        key_event(KeyRelease,10,1);
        key_event(KeyRelease,(unsigned int)code,0);
        Sys_SendKeyEvents();
        assert(key_count_test==4 && !grabs);
        assert(keys[1].key==(int)symbols[code] && keys[1].down);
        assert(keys[3].key==(int)symbols[code] && !keys[3].down);
        assert(!held_shift && !keydown[symbols[code]]);
    }
}

static void test_focus_and_grabs(void)
{
    reset_test();
    IN_Commands();
    assert(grabs==1 && xgl_grabbed && warps==1);
    /* The keyboard is taken with the pointer, and once. */
    assert(key_grabs==1 && xgl_keys_grabbed);
    IN_Commands();
    assert(grabs==1 && key_grabs==1);
    key_event(KeyPress,21,0);
    key_event(KeyPress,10,0);
    button_event(ButtonPress,1);
    Sys_SendKeyEvents();
    assert(held_forward && held_attack && held_shift);
    (void)event_slot(FocusOut);
    Sys_SendKeyEvents();
    assert(!held_forward && !held_attack && !held_shift);
    assert(releases('w')==1 && releases(K_MOUSE1)==1 && releases(K_SHIFT)==1);
    assert(key_clears==1 && !xgl_grabbed && ungrabs==1);
    assert(!xgl_keys_grabbed && key_ungrabs==1);
    IN_Commands();
    assert(grabs==1 && key_grabs==1);
    reset_test();
    IN_Commands();
    button_event(ButtonPress,1);
    Sys_SendKeyEvents();
    key_dest=key_menu;
    IN_Commands();
    assert(!held_attack && releases(K_MOUSE1)==1 && !xgl_grabbed && ungrabs==1);
    assert(!xgl_keys_grabbed && key_ungrabs==1);
    IN_Commands();
    assert(grabs==1 && key_grabs==1 && key_ungrabs==1);
    key_dest=key_console;
    IN_Commands();
    assert(key_grabs==1);
    key_dest=key_game;
    cl.paused=true;
    IN_Commands();
    assert(!xgl_grabbed && grabs==1 && !xgl_keys_grabbed && key_grabs==1);
    cl.paused=false;
    grab_result=1;
    IN_Commands();
    assert(!xgl_grabbed && grabs==2 && warps==1);
    /* The keyboard is given although the pointer is not. */
    assert(xgl_keys_grabbed && key_grabs==2);
    grab_result=GrabSuccess;
    IN_Commands();
    assert(xgl_grabbed && grabs==3 && warps==2 && key_grabs==2);
}

/* The keyboard is the game's while it is played, whatever the pointer. */
static void test_keyboard_taken(void)
{
    /* Without the mouse the keyboard is taken all the same. */
    reset_test();
    xgl_mouse=0;
    IN_Commands();
    assert(!grabs && !xgl_grabbed && key_grabs==1 && xgl_keys_grabbed);
    assert(switch_finishes==1);
    /* Giving it back is an Xlib call: the switch is waited for. */
    switch_busy_test=1;
    key_dest=key_menu;
    IN_Commands();
    assert(switch_finishes==2 && !switch_busy_test && key_ungrabs==1 && !xgl_keys_grabbed);
    /* xgl_keygrab 0 leaves the keyboard alone, and gives it back at once. */
    reset_test();
    xgl_keygrab.value=0;
    IN_Commands();
    assert(grabs==1 && xgl_grabbed && !key_grabs && !xgl_keys_grabbed);
    xgl_keygrab.value=1;
    IN_Commands();
    assert(key_grabs==1 && xgl_keys_grabbed && grabs==1);
    xgl_keygrab.value=0;
    IN_Commands();
    assert(key_ungrabs==1 && !xgl_keys_grabbed && xgl_grabbed && !ungrabs);
    /* Not given: asked again after a quarter second, not every frame, and
     * the switch thread is left alone meanwhile. */
    reset_test();
    key_grab_result=1;
    realtime=10;
    IN_Commands();
    assert(key_grabs==1 && !xgl_keys_grabbed && xgl_grabbed && switch_finishes==1);
    realtime=10.2;
    IN_Commands();
    assert(key_grabs==1 && switch_finishes==1);
    realtime=10.25;
    IN_Commands();
    assert(key_grabs==2 && !xgl_keys_grabbed && switch_finishes==2);
    key_grab_result=GrabSuccess;
    realtime=10.4;
    IN_Commands();
    assert(key_grabs==2);
    realtime=10.5;
    IN_Commands();
    assert(key_grabs==3 && xgl_keys_grabbed);
    /* No focus, no keyboard. */
    reset_test();
    xgl_focused=0;
    IN_Commands();
    assert(!key_grabs && !grabs);
    /* Shutting input down gives both back and takes neither again. */
    reset_test();
    IN_Commands();
    assert(xgl_keys_grabbed && xgl_grabbed);
    IN_Shutdown();
    assert(!xgl_keys_grabbed && !xgl_grabbed && key_ungrabs==1 && ungrabs==1);
    IN_Commands();
    assert(key_grabs==1 && grabs==1);

    /* X reports the game's own taking and giving back of the keyboard as
     * focus events where the window manager keeps the focus on a window
     * around this one. None of them is a loss of the focus. */
    reset_test();
    IN_Commands();
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    hold_code(21,1);
    key_count_test=0;
    event_slot(FocusOut)->xfocus.mode=NotifyGrab;
    event_slot(FocusIn)->xfocus.mode=NotifyGrab;
    Sys_SendKeyEvents();
    assert(xgl_focused && held_forward && !key_count_test && !key_clears);
    assert(xgl_keys_grabbed && xgl_grabbed && !ungrabs && !key_ungrabs);
    key_dest=key_menu;
    IN_Commands();
    assert(key_ungrabs==1);
    event_slot(FocusOut)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(xgl_focused && held_forward && !key_count_test && !key_clears);
    /* So the keyboard and the pointer are taken again after the menu. */
    key_dest=key_game;
    IN_Commands();
    assert(key_grabs==2 && grabs==2 && xgl_keys_grabbed && xgl_grabbed);
}

/* A held key stays held: X repeats only the key pressed last, so nothing
 * would put right a release the game should not have believed. */
static void test_held_keys_stay_held(void)
{
    /* A window manager takes the keyboard for a moment and gives it back. */
    reset_test();
    IN_Commands();
    key_event(KeyPress,21,0);
    key_event(KeyPress,10,0);
    button_event(ButtonPress,1);
    Sys_SendKeyEvents();
    assert(held_forward && held_shift && held_attack);
    hold_code(21,1);
    event_slot(FocusOut)->xfocus.mode=NotifyGrab;
    Sys_SendKeyEvents();
    assert(held_forward && held_shift && held_attack && !key_clears);
    assert(xgl_focused && xgl_grabbed && !keymap_queries);
    /* Shift was let go meanwhile; forward was not, and the mouse button is
     * no key of the keyboard's. */
    key_count_test=0;
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(keymap_queries==1 && key_count_test==1);
    assert(keys[0].key==K_SHIFT && !keys[0].down);
    assert(held_forward && held_attack && !held_shift && xgl_focused);
    /* The focus really lost releases everything, as before, and the
     * keyboard is not asked. */
    event_slot(FocusOut)->xfocus.mode=NotifyNormal;
    Sys_SendKeyEvents();
    assert(!held_forward && !held_attack && key_clears==1 && !xgl_focused);
    /* The focus comes back with forward still held: X will not repeat it
     * unless it was the key pressed last, so it is pressed again here. */
    key_count_test=0;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(xgl_focused && keymap_queries==2);
    assert(key_count_test==1 && keys[0].key=='w' && keys[0].down && held_forward);
    /* A FocusOut of the third kind, while another has the keyboard, is a
     * loss too. */
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    event_slot(FocusOut)->xfocus.mode=NotifyWhileGrabbed;
    Sys_SendKeyEvents();
    assert(!held_forward && key_clears==2 && !xgl_focused);

    /* Half of an autorepeat pair: the release has come and its press has
     * not. X says the key is down, and the release is not believed. */
    reset_test();
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    hold_code(21,1);
    key_count_test=0;
    key_event(KeyRelease,21,0);
    Sys_SendKeyEvents();
    assert(held_forward && !key_count_test && keymap_queries==1);
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    assert(held_forward && key_count_test==1 && keys[0].down && keymap_queries==1);
    /* Let go in earnest: X says so, and it is released. */
    hold_code(21,0);
    key_count_test=0;
    key_event(KeyRelease,21,0);
    Sys_SendKeyEvents();
    assert(!held_forward && key_count_test==1 && keymap_queries==2);
    /* Let go and pressed again within a frame, with the mouse moving
     * between: X has the key down, but its new press is waiting, at a later
     * time than the release. Two quick presses are still two. */
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    hold_code(21,1);
    key_count_test=0;
    key_event(KeyRelease,21,0);
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    assert(key_count_test==2 && !keys[0].down && keys[1].down && held_forward);
    assert(keymap_queries==3 && event_scans==2);
    key_count_test=0;
    key_event(KeyRelease,21,0);
    motion_event(160,120);
    key_event(KeyPress,22,0);
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    assert(key_count_test==3 && keys[0].key=='w' && !keys[0].down);
    assert(keys[1].key=='[' && keys[2].key=='w' && keys[2].down && held_forward);
    assert(keymap_queries==4 && event_scans==3);
    /* The whole pair is dropped as before, unasked. */
    key_count_test=0;
    key_event(KeyRelease,21,0); key_event(KeyPress,21,0);
    queue[queue_count-1].xkey.time=queue[queue_count-2].xkey.time;
    Sys_SendKeyEvents();
    assert(held_forward && key_count_test==1 && keys[0].down && keymap_queries==4);
    assert(event_scans==3);
}

/* A release is not believed because something follows it. This is what
 * stopped a held key: the press of its repeat went to a window manager,
 * whose key combination it completed, and the release came alone. */
static void test_release_is_checked(void)
{
    /* The mouse moves after the release; X has the key down. */
    reset_test();
    IN_Commands();
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    hold_code(21,1);
    key_count_test=0;
    key_event(KeyRelease,21,0);
    motion_event(170,120);
    Sys_SendKeyEvents();
    assert(held_forward && !key_count_test && keymap_queries==1 && event_scans==1);
    /* The press of another key follows it. */
    hold_code(22,1);
    key_event(KeyRelease,21,0);
    key_event(KeyPress,22,0);
    Sys_SendKeyEvents();
    assert(held_forward && key_count_test==1 && keys[0].key=='[' && keys[0].down);
    assert(keymap_queries==2);
    /* A press of the key itself at the release's own time, with something
     * between them, is no new press either. */
    key_count_test=0;
    key_event(KeyRelease,21,0);
    motion_event(160,120);
    key_event(KeyPress,21,0);
    queue[queue_count-1].xkey.time=queue[queue_count-3].xkey.time;
    Sys_SendKeyEvents();
    assert(held_forward && key_count_test==1 && keys[0].down && keymap_queries==3);
    /* Only a press shows that the key was pressed again: a second release
     * of it at a later time does not. */
    key_count_test=0;
    key_event(KeyRelease,21,0);
    motion_event(160,120);
    key_event(KeyRelease,21,0);
    Sys_SendKeyEvents();
    assert(held_forward && !key_count_test && keymap_queries==5);
    keymap_queries=3;
    /* The window manager takes the keyboard: the release, then the report
     * that the keyboard is taken, then the report that it is back. Forward
     * is never let go, and the focus is kept. */
    key_count_test=0;
    key_event(KeyRelease,21,0);
    event_slot(FocusOut)->xfocus.mode=NotifyGrab;
    Sys_SendKeyEvents();
    assert(held_forward && !key_count_test && xgl_focused && keymap_queries==4);
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(held_forward && !key_count_test && xgl_focused && keymap_queries==5);
    /* With X saying the key is up, a release that something follows is
     * believed, and nothing is looked for. */
    hold_code(21,0);
    event_scans=0;
    key_event(KeyRelease,21,0);
    motion_event(170,120);
    Sys_SendKeyEvents();
    assert(!held_forward && key_count_test==1 && !keys[0].down);
    assert(keymap_queries==6 && !event_scans);
    /* The press of another key at the release's own time makes no pair. */
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    key_count_test=0;
    key_event(KeyRelease,21,0); key_event(KeyPress,22,0);
    queue[queue_count-1].xkey.time=queue[queue_count-2].xkey.time;
    Sys_SendKeyEvents();
    assert(!held_forward && key_count_test==2 && keys[0].key=='w' && !keys[0].down);
    assert(keys[1].key=='[' && keys[1].down && keymap_queries==7);
}

/* When the keyboard comes back, the keys still held that are bound to an
 * action lasting as long as they are held are pressed again, and only
 * where a press reaches that binding. */
static void test_keys_pressed_again(void)
{
    /* A release was believed that should not have been, by whatever means:
     * the game has forward up and X has it down. Shift is held too and the
     * game never saw it pressed; '1' is held and is no such key. */
    reset_test();
    IN_Commands();
    hold_code(21,1); hold_code(10,1); hold_code(20,1);
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(key_count_test==2 && held_forward && held_shift && !keydown['1']);
    assert(keys[0].down && keys[1].down && keymap_queries==1);
    /* Once is enough: nothing more at the next report. */
    key_count_test=0;
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(!key_count_test && keymap_queries==2);
    /* A key with no binding at all. */
    reset_test();
    keybindings['w']=NULL;
    hold_code(21,1);
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test && xgl_focused);
    /* In the console or the menu a press would type or choose. */
    reset_test();
    key_dest=key_console;
    hold_code(21,1);
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test);
    key_dest=key_menu;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test);
    key_dest=key_message;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test);
    /* With the console forced down over everything, the same. */
    key_dest=key_game;
    con_forcedup=true;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test);
    /* A press during a demo would bring up the menu. */
    con_forcedup=false;
    cls.demoplayback=true;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(!key_count_test);
    cls.demoplayback=false;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(key_count_test==1 && held_forward);
    /* The mouse buttons are not the keyboard's: one down in the game is
     * left down, in the menu as well, and a key let go is let go there. */
    reset_test();
    key_dest=key_menu;
    Key_Event(K_MOUSE1,true); Key_Event(K_MWHEELDOWN,true); Key_Event('w',true);
    key_count_test=0;
    (void)event_slot(FocusIn);
    Sys_SendKeyEvents();
    assert(key_count_test==1 && keys[0].key=='w' && !keys[0].down);
    assert(keydown[K_MOUSE1] && keydown[K_MWHEELDOWN]);
}

/* xgl_keylog 1 says what was done with each doubtful release and each
 * report of the keyboard going and coming; off, it says nothing. */
static void test_key_log(void)
{
    reset_test();
    IN_Commands();
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    hold_code(21,1);
    key_event(KeyRelease,21,0);
    event_slot(FocusOut)->xfocus.mode=NotifyGrab;
    hold_code(10,1);
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(held_shift);
    hold_code(10,0);
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    Sys_SendKeyEvents();
    assert(!held_shift);
    key_dest=key_menu;
    IN_Commands();
    assert(!log_lines && !log_text[0]);

    reset_test();
    xgl_keylog.value=1;
    realtime=12.5;
    IN_Commands();
    assert(log_lines==1 && strstr(log_text,"XGL keys 12.500: keyboard taken for the game\n"));
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    assert(log_lines==1);
    /* Not believed, and what followed it. */
    hold_code(21,1);
    key_event(KeyRelease,21,0);
    event_slot(FocusOut)->xfocus.mode=NotifyGrab;
    Sys_SendKeyEvents();
    assert(log_lines==3);
    assert(strstr(log_text,"release of w (code 21) not believed, X has the key down; focus out followed\n"));
    assert(strstr(log_text,"focus out, grab, detail 0\n"));
    /* Shift held and unseen is pressed again; an autorepeat pair is not
     * doubtful and is not reported. */
    hold_code(10,1);
    event_slot(FocusIn)->xfocus.mode=NotifyUngrab;
    queue[queue_count-1].xfocus.detail=5;
    key_event(KeyRelease,21,0); key_event(KeyPress,21,0);
    queue[queue_count-1].xkey.time=queue[queue_count-2].xkey.time;
    Sys_SendKeyEvents();
    assert(log_lines==5);
    assert(strstr(log_text,"focus in, ungrab, detail 5\n"));
    assert(strstr(log_text,"SHIFT is still held, pressed again\n"));
    /* Believed for each of the two reasons. */
    key_event(KeyRelease,21,0);
    motion_event(160,120);
    key_event(KeyPress,21,0);
    Sys_SendKeyEvents();
    assert(log_lines==6);
    assert(strstr(log_text,"release of w (code 21) believed, the key was pressed again after it; mouse motion followed\n"));
    hold_code(21,0);
    key_event(KeyRelease,21,0);
    Sys_SendKeyEvents();
    assert(log_lines==7);
    assert(strstr(log_text,"release of w (code 21) believed, X has the key up; nothing followed\n"));
    /* A key let go while the keyboard was away, and the other modes. */
    hold_code(10,0);
    event_slot(FocusIn)->xfocus.mode=NotifyWhileGrabbed;
    Sys_SendKeyEvents();
    assert(log_lines==9);
    assert(strstr(log_text,"focus in, while grabbed, detail 0\n"));
    assert(strstr(log_text,"SHIFT was let go meanwhile\n"));
    event_slot(FocusOut)->xfocus.mode=NotifyNormal;
    Sys_SendKeyEvents();
    assert(log_lines==11);
    assert(strstr(log_text,"focus out, normal, detail 0\n"));
    assert(strstr(log_text,"keyboard given back\n"));
    /* Not given. */
    log_text[0]=0;
    (void)event_slot(FocusIn);
    key_grab_result=1;
    Sys_SendKeyEvents();
    assert(strstr(log_text,"focus in, normal, detail 0\n"));
    assert(strstr(log_text,"keyboard not given, asked again shortly\n"));
    /* A release of a key the game has no number for. */
    log_text[0]=0;
    key_event(KeyRelease,44,0);
    Sys_SendKeyEvents();
    assert(strstr(log_text,"release of no game key (code 44) believed, X has the key up; nothing followed\n"));
}

static void test_buttons_and_motion(void)
{
    usercmd_t command;
    reset_test();
    IN_Commands();
    button_event(ButtonPress,4); button_event(ButtonRelease,4);
    button_event(ButtonPress,5); button_event(ButtonRelease,5);
    button_event(ButtonPress,2); button_event(ButtonRelease,2);
    button_event(ButtonPress,3); button_event(ButtonRelease,3);
    Sys_SendKeyEvents();
    assert(key_count_test==8 && keys[0].key==K_MWHEELUP && keys[2].key==K_MWHEELDOWN);
    assert(keys[4].key==K_MOUSE3 && keys[6].key==K_MOUSE2);
    assert(releases(K_MWHEELUP)==1 && releases(K_MWHEELDOWN)==1);
    motion_event(170,115);
    Sys_SendKeyEvents();
    assert(warps==2);
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    assert(cl.viewangles[YAW]==-5 && command.forwardmove==30 && command.sidemove==0);
    motion_event(160,120); /* The warp notification must add no movement. */
    Sys_SendKeyEvents();
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    assert(cl.viewangles[YAW]==-5 && command.forwardmove==0);
    in_mlook.state=1;
    xgl_mouse_x=2; xgl_mouse_y=4;
    IN_Move(&command);
    assert(cl.viewangles[YAW]==-6 && cl.viewangles[PITCH]==4 && pitch_stops==1);
    xgl_mouse_y=1000;
    IN_Move(&command);
    assert(cl.viewangles[PITCH]==80);
    xgl_mouse_y=-1000;
    IN_Move(&command);
    assert(cl.viewangles[PITCH]==-70);
    in_strafe.state=1;
    xgl_mouse_x=3; xgl_mouse_y=2;
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    assert(command.sidemove==24 && command.forwardmove==-12 && cl.viewangles[YAW]==-6);
    noclip_anglehack=true;
    xgl_mouse_y=2;
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    assert(command.upmove==-12 && command.forwardmove==0);
    in_strafe.state=0; lookstrafe.value=1;
    xgl_mouse_x=3; xgl_mouse_y=2;
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    assert(command.sidemove==24 && cl.viewangles[YAW]==-6 && cl.viewangles[PITCH]==-68);
    IN_ClearStates();
    xgl_mouse_filter.value=1; lookstrafe.value=0; in_mlook.state=0;
    xgl_mouse_x=10;
    IN_Move(&command);
    assert(fabs(cl.viewangles[YAW]+8.5f)<.00001);
    IN_Move(&command);
    assert(fabs(cl.viewangles[YAW]+11.0f)<.00001);
}

static void test_resize_limits(void)
{
    XEvent *event;
    reset_test();
    key_dest=key_menu;
    xgl_mouse_x=20;
    event=event_slot(ConfigureNotify);
    event->xconfigure.width=640;
    event->xconfigure.height=480;
    Sys_SendKeyEvents();
    assert(vid.width==640 && vid.height==480 && vid.conwidth==640 && vid.conheight==480);
    assert(backend_resizes==1 && status_redraws==1 && console_resizes==1);
    assert(vid.recalc_refdef && xgl_mouse_x==0 && !resize_calls);
    event=event_slot(ConfigureNotify);
    event->xconfigure.width=1;
    event->xconfigure.height=1;
    Sys_SendKeyEvents();
    assert(resize_calls==1 && requested_width==320 && requested_height==200);
    assert(vid.width==320 && vid.height==200 && backend_resizes==2);
    event=event_slot(ConfigureNotify);
    event->xconfigure.width=320;
    event->xconfigure.height=200;
    status_redraws=0;
    Sys_SendKeyEvents();
    /* The same size: the window only moved. Its hidden buffer may not have
     * come with it, so a status bar left in place is drawn again. */
    assert(resize_calls==1 && backend_resizes==2 && status_redraws==1);
    event=event_slot(MapNotify);
    Sys_SendKeyEvents();
    assert(status_redraws==2 && backend_resizes==2);
    event=event_slot(ConfigureNotify);
    event->xconfigure.width=5000;
    event->xconfigure.height=9000;
    Sys_SendKeyEvents();
    assert(resize_calls==2 && requested_width==4096 && requested_height==4096);
    assert(vid.width==4096 && vid.height==4096 && backend_resizes==3);
    assert(!grabs);
}

/* With the buffer switch on its own thread the backend reads X input just
 * before it hands a switch over, and the game acts on it afterwards without
 * touching Xlib while that thread is busy. */
/* A size chosen in the video menu resizes the window and brings it to the
 * front, so that one grown under another window is not left there. */
static void test_menu_resize_raises(void)
{
    reset_test();
    raise_calls = raised_after_resize = 0;
    xgl_menu_mode = 1;
    XGL_VideoMenuKey(K_ENTER);
    assert(resize_calls==1 && requested_width==640 && requested_height==480);
    assert(raise_calls==1 && raised_after_resize==1);
    /* Moving through the menu resizes and raises nothing. */
    XGL_VideoMenuKey(K_DOWNARROW);
    assert(resize_calls==1 && raise_calls==1 && xgl_menu_mode==2);
}

static void test_read_then_act(void)
{
    usercmd_t command;
    int i;
    reset_test();
    IN_Commands();
    /* Taking the pointer is an Xlib call: any switch is waited for first. */
    assert(xgl_grabbed && warps==1 && switch_finishes==1);
    switch_finishes=0;
    key_event(KeyPress,21,0);
    motion_event(170,115);
    /* An autorepeat pair: the release is dropped where it is read. */
    key_event(KeyRelease,22,0); key_event(KeyPress,22,0);
    queue[queue_count-1].xkey.time=queue[queue_count-2].xkey.time;
    XGL_ReadInput();
    /* Read, the pointer put back, and nothing acted on. */
    assert(queue_read==queue_count && key_count_test==0 && warps==2);
    assert(xgl_mouse_x==0 && xgl_mouse_y==0);
    /* What arrives while the switch thread is busy waits in the X queue. */
    switch_busy_test=1;
    motion_event(180,120);
    Sys_SendKeyEvents();
    assert(queue_read==queue_count-1 && switch_busy_test && !switch_finishes);
    assert(key_count_test==2 && keys[0].key=='w' && keys[0].down);
    assert(keys[1].key=='[' && keys[1].down);
    assert(xgl_mouse_x==10 && xgl_mouse_y==-5);
    /* The pointer was put back when that was read: the next movement is
     * measured from the center. */
    switch_busy_test=0;
    Sys_SendKeyEvents();
    assert(queue_read==queue_count && xgl_mouse_x==30 && xgl_mouse_y==-5 && warps==3);
    memset(&command,0,sizeof(command));
    IN_Move(&command);
    /* A second call with nothing new reads and acts on nothing. */
    Sys_SendKeyEvents();
    assert(key_count_test==2 && warps==3 && xgl_mouse_x==0);
    /* Giving the pointer back is an Xlib call: the switch is waited for. */
    switch_busy_test=1;
    key_dest=key_console;
    Sys_SendKeyEvents();
    assert(switch_finishes==1 && !switch_busy_test && ungrabs==1 && !xgl_grabbed);
    /* More than the queue holds at once is all acted on in one call. */
    key_count_test=0;
    for(i=0;i<50;++i) { button_event(ButtonPress,1); button_event(ButtonRelease,1); }
    Sys_SendKeyEvents();
    assert(queue_read==queue_count && key_count_test==100);
    /* While the thread is busy, only as much as was read. */
    key_count_test=0;
    for(i=0;i<50;++i) { button_event(ButtonPress,1); button_event(ButtonRelease,1); }
    XGL_ReadInput();
    assert(queue_count-queue_read==100-(XGL_EVENT_QUEUE-1));
    switch_busy_test=1;
    Sys_SendKeyEvents();
    assert(key_count_test==XGL_EVENT_QUEUE-1 && switch_busy_test);
    switch_busy_test=0;
    Sys_SendKeyEvents();
    assert(key_count_test==100 && queue_read==queue_count);
}

int main(void)
{
    test_shift_identity();
    test_focus_and_grabs();
    test_keyboard_taken();
    test_held_keys_stay_held();
    test_release_is_checked();
    test_keys_pressed_again();
    test_key_log();
    test_buttons_and_motion();
    test_resize_limits();
    test_menu_resize_raises();
    test_read_then_act();
    puts("XGL input adapter tests passed (no X server)");
    return 0;
}
