// 模拟引擎，跑真正的 menu.dll 和 client.dll。每次重绘只记画了什么、画到哪儿，够查遮挡和输入了。
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../upstream/cs16-client-main/engine/menu_int.h"
typedef int(__cdecl *message_t)(const char *, int, void *);
static message_t baldi_message;
static int draws, images, texts, commands, menu_draws, trans_modes, normal_modes, menu_sounds;
static char last_command[200];
static int item_uses, secondary_starts, secondary_stops, rightclick_checks;
static int token = 1, playing, load_checks, warning_pic, current_pic, spin_pic[48], spin_seen, warning_seen,
           load_letters;
static int map_count, queued_map, spin_x, spin_y, spin_side;
#define MAX_CAPTURED_SPRITES 256
#define MAX_DRAW_EVENTS 4096

typedef struct {
    int kind, sprite, frame, x, y, w, h, r, g, b, a;
} draw_event_t;

static char sprite_paths[MAX_CAPTURED_SPRITES][160];
static draw_event_t draw_events[MAX_DRAW_EVENTS];
static int current_sprite, draw_event_count, render_checks, classic_checks;
static int sprite_red, sprite_green, sprite_blue;

static void capture_reset(void) {
    draw_event_count = 0;
}

static draw_event_t *capture_event(void) {
    if (draw_event_count >= MAX_DRAW_EVENTS) return NULL;
    return &draw_events[draw_event_count++];
}

// 返回绘制顺序，负数说明这帧根本没画。后画的东西可能挡住前面的。
static int sprite_event(const char *name) {
    int i;
    char suffix[100];
    snprintf(suffix, sizeof(suffix), "/%s.spr", name);
    for (i = 0; i < draw_event_count; i++)
        if (draw_events[i].kind == 1 && draw_events[i].sprite > 0 &&
            draw_events[i].sprite < MAX_CAPTURED_SPRITES &&
            strstr(sprite_paths[draw_events[i].sprite], suffix))
            return i;
    return -1;
}

static int sprite_frame(const char *name) {
    int index = sprite_event(name);
    return index < 0 ? -1 : draw_events[index].frame;
}

static int sprite_rect(const char *name, int x, int y, int w, int h) {
    int index = sprite_event(name);
    return index >= 0 && draw_events[index].x == x && draw_events[index].y == y &&
           draw_events[index].w == w && draw_events[index].h == h;
}

static int fill_event(int x, int y, int w, int h, int r, int g, int b, int a) {
    int i;
    for (i = 0; i < draw_event_count; i++) {
        draw_event_t *event = &draw_events[i];
        if (event->kind == 2 && event->x == x && event->y == y && event->w == w && event->h == h &&
            event->r == r && event->g == g && event->b == b && event->a == a)
            return i;
    }
    return -1;
}

static int *engine[160];

static void __cdecl render_mode(int mode) {
    if (mode == 2) trans_modes++;
    if (mode == 0) normal_modes++;
}

static struct {
    int version;
    void(__cdecl *RenderMode)(int);
} triapi = {1, render_mode};

typedef struct {
    int size, width, height, flags, char_height;
    short widths[256];
} screeninfo_t;

static int test_width = 640, test_height = 480, pointer_x = 490, pointer_y = 375;

static int __cdecl get_screen(screeninfo_t *s) {
    s->width = test_width;
    s->height = test_height;
    return 1;
}

static void *__cdecl spr_load(const char *path) {
    images++;
    ++token;
    if (token < MAX_CAPTURED_SPRITES) snprintf(sprite_paths[token], sizeof(sprite_paths[token]), "%s", path);
    return (void *)(size_t)token;
}

static void __cdecl spr_set(void *spr, int r, int g, int b) {
    current_sprite = (int)(size_t)spr;
    sprite_red = r;
    sprite_green = g;
    sprite_blue = b;
}

static void __cdecl spr_draw(int frame, int x, int y, const void *rc, int src, int dst, int w, int h) {
    draw_event_t *event = capture_event();
    if (event) {
        memset(event, 0, sizeof(*event));
        event->kind = 1;
        event->sprite = current_sprite;
        event->r = sprite_red;
        event->g = sprite_green;
        event->b = sprite_blue;
        event->frame = frame;
        event->x = x;
        event->y = y;
        event->w = w;
        event->h = h;
    }
    (void)rc;
    (void)src;
    (void)dst;
    draws++;
}

static void __cdecl fill(int x, int y, int w, int h, int r, int g, int b, int a) {
    draw_event_t *event = capture_event();
    if (event) {
        memset(event, 0, sizeof(*event));
        event->kind = 2;
        event->x = x;
        event->y = y;
        event->w = w;
        event->h = h;
        event->r = r;
        event->g = g;
        event->b = b;
        event->a = a;
    }
    draws++;
}

static int __cdecl hook(const char *name, message_t callback) {
    if (!strcmp(name, "BaldiUI")) baldi_message = callback;
    return 1;
}

static int __cdecl command(const char *s) {
    snprintf(last_command, sizeof(last_command), "%s", s);
    commands++;
    if (!strcmp(s, "baldi_useitem\n")) item_uses++;
    if (!strcmp(s, "+attack2\n")) secondary_starts++;
    if (!strcmp(s, "-attack2\n")) secondary_stops++;
    return 1;
}

static int __cdecl draw_text(int x, int y, char *s) {
    (void)x;
    (void)y;
    (void)s;
    texts++;
    return 1;
}

static void __cdecl set_color(float r, float g, float b) {
    (void)r;
    (void)g;
    (void)b;
}

static void __cdecl mouse(int *x, int *y) {
    *x = pointer_x;
    *y = pointer_y;
}

static void send_baldi(const char *str) {
    baldi_message("BaldiUI", (int)strlen(str) + 1, (void *)str);
}

static HIMAGE pic_load(const char *name, const byte *raw, int size, int flags) {
    int i;
    (void)raw;
    (void)size;
    (void)flags;
    images++;
    token++;
    if (strstr(name, "/warning.png")) warning_pic = token;
    if (sscanf(name, "gfx/baldi_original/ui/spin%d.png", &i) == 1 && i >= 0 && i < 48) spin_pic[i] = token;
    return token;
}

static void pic_free(const char *name) {
    (void)name;
}

static void pic_set(HIMAGE image, int r, int g, int b, int a) {
    current_pic = image;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

static void pic_draw(int x, int y, int w, int h, const wrect_t *rc) {
    menu_draws++;
    if (current_pic == warning_pic && w == 640 && h == 480) warning_seen++;
    if (rc) load_letters++;
    for (int i = 0; i < 48; i++)
        if (current_pic == spin_pic[i]) {
            spin_seen = i;
            spin_x = x;
            spin_y = y;
            spin_side = w == h ? w : 0;
            break;
        }
}

static void menu_fill(int x, int y, int w, int h, int r, int g, int b, int a) {
    (void)x;
    (void)y;
    (void)w;
    (void)h;
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    menu_draws++;
}

static int menu_text(int x, int y, const char *s) {
    (void)x;
    (void)y;
    (void)s;
    return 1;
}

static void menu_color(int r, int g, int b, int a) {
    (void)r;
    (void)g;
    (void)b;
    (void)a;
}

static void menu_command(int now, const char *str) {
    if (strstr(str, "map baldi_original")) {
        map_count++;
        queued_map = !now;
    }
    snprintf(last_command, sizeof(last_command), "%s", str);
    commands++;
}

static void menu_sound(const char *name) {
    if (strstr(name, "baldi_original/npc/")) menu_sounds++;
}

static int last_dest, pause_checks, pointer_captured = 1;
static float reticle = 1, ignore_mouse;

static float __cdecl read_setting(const char *name) {
    return !strcmp(name, "crosshair") ? reticle : ignore_mouse;
}

static void __cdecl set_setting(const char *name, float v) {
    if (!strcmp(name, "crosshair"))
        reticle = v;
    else if (!strcmp(name, "m_ignore"))
        ignore_mouse = v;
}

static void __cdecl capture_pointer(int enable) {
    pointer_captured = enable;
}

static void key_dest(int dest) {
    last_dest = dest;
}

static int in_game(void) {
    return playing;
}

static void fail(const char *message) {
    fprintf(stderr, "FAIL %s\n", message);
    exit(1);
}

#define REQUIRE(test, message)                                                                               \
    if (!(test)) fail(message)
#define LOAD_CHECK(test, message)                                                                            \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        load_checks++;                                                                                       \
    } while (0)
#define CLASSIC(test, message)                                                                               \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        classic_checks++;                                                                                    \
    } while (0)
#define PAUSE_TEST(test, message)                                                                            \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        pause_checks++;                                                                                      \
    } while (0)
#define RIGHT_REQUIRE(test, message)                                                                         \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        rightclick_checks++;                                                                                 \
    } while (0)
#define RENDER_REQUIRE(test, message)                                                                        \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        render_checks++;                                                                                     \
    } while (0)

// 字库第 0 帧是空格。按基线把字形还原成一行字，空串也能用来断言这一行没画。
static int text_at(int y, const char *text) {
    int i, offset = 0;
    for (i = 0; i < draw_event_count; i++) {
        draw_event_t *glyph = &draw_events[i];
        if (glyph->kind != 1 || glyph->y != y || !strstr(sprite_paths[glyph->sprite], "/font_comic.spr"))
            continue;
        if (!text[offset] || glyph->frame + 32 != text[offset++]) return 0;
    }
    return !text[offset];
}

int main(int argc, char **argv) {
    HMODULE proxy, menu;
    UI_FUNCTIONS ui;
    ui_enginefuncs_t api;
    ui_globalvars_t global;
    void *secured[44] = {0};
    typedef int(__cdecl * initialize_t)(void *, int);
    typedef void(__cdecl * void_t)(void);
    typedef int(__cdecl * redraw_t)(float, int);
    typedef int(__cdecl * key_t)(int, int, const char *);
    typedef int(__cdecl * get_menu_t)(UI_FUNCTIONS *, ui_enginefuncs_t *, ui_globalvars_t *);
    redraw_t redraw;
    key_t key;
    void(__cdecl * mouse_event)(int);
    int uses_before, starts_before, stops_before;

    // 这份表直接照 Xash 的 cdll_int.h 填。和 client.dll 各写一份，槽位抄岔了才测得出来。
    engine[0] = (int *)spr_load;
    engine[4] = (int *)spr_set;
    engine[11] = (int *)fill;
    engine[12] = (int *)get_screen;
    engine[18] = (int *)hook;
    engine[20] = (int *)command;
    engine[15] = (int *)read_setting;
    engine[37] = (int *)set_setting;
    engine[100] = (int *)capture_pointer;
    engine[27] = (int *)draw_text;
    engine[28] = (int *)set_color;
    engine[49] = (int *)mouse;
    engine[82] = (int *)&triapi;
    engine[112] = (int *)spr_draw;
    engine[130] = (int *)fill;
    (void)argv;
    proxy = LoadLibraryA(argc > 1 ? "cstrike\\cl_dlls\\client.dll" : "client.dll");
    REQUIRE(proxy, "proxy LoadLibrary");
    REQUIRE(GetProcAddress(proxy, "F") != NULL, "secured F export");
    ((void(__cdecl *)(void *))GetProcAddress(proxy, "F"))(secured);
    REQUIRE(secured[0] == GetProcAddress(proxy, "Initialize"), "F overrides Initialize");
    REQUIRE(secured[3] == GetProcAddress(proxy, "HUD_Redraw"), "F overrides HUD_Redraw");
    REQUIRE(GetProcAddress(proxy, "CAM_Think") != NULL, "forwarded CAM_Think after F");
    REQUIRE(((initialize_t)secured[0])(engine, 7), "Initialize");
    ((void_t)secured[1])();
    REQUIRE(baldi_message, "BaldiUI hook");
    REQUIRE(((int(__cdecl *)(void))secured[2])(), "HUD_VidInit");
    redraw = (redraw_t)secured[3];
    key = (key_t)secured[34];
    mouse_event = (void(__cdecl *)(int))secured[11];
    REQUIRE(mouse_event != NULL, "F mouse event callback");
    send_baldi("H|1|2|200|1|1|2|3|0|0");
    redraw(0, 0);
    REQUIRE(draws > 0, "H draw");

    // 同一个右键可能走 HUD_Key_Event，也可能走 IN_MouseEvent，甚至两边都来。
    uses_before = item_uses;
    starts_before = secondary_starts;
    key(1, 242, "");
    key(0, 242, "");
    RIGHT_REQUIRE(item_uses == uses_before + 1 && secondary_starts == starts_before,
                  "key-only short click uses exactly one item");
    uses_before = item_uses;
    starts_before = secondary_starts;
    mouse_event(2);
    mouse_event(0);
    RIGHT_REQUIRE(item_uses == uses_before + 1 && secondary_starts == starts_before,
                  "mouse-bit-only short click uses exactly one item");
    uses_before = item_uses;
    mouse_event(2);
    mouse_event(2);
    mouse_event(3);
    mouse_event(2);
    RIGHT_REQUIRE(item_uses == uses_before, "held bit does not consume before release");
    mouse_event(0);
    mouse_event(0);
    RIGHT_REQUIRE(item_uses == uses_before + 1, "repeated masks and other buttons consume once");
    uses_before = item_uses;
    starts_before = secondary_starts;
    key(1, 242, "");
    mouse_event(2);
    key(1, 242, "");
    mouse_event(2);
    key(0, 242, "");
    mouse_event(0);
    key(0, 242, "");
    RIGHT_REQUIRE(item_uses == uses_before + 1 && secondary_starts == starts_before,
                  "duplicate key-first delivery consumes once");
    uses_before = item_uses;
    starts_before = secondary_starts;
    mouse_event(2);
    key(1, 242, "");
    mouse_event(0);
    key(0, 242, "");
    RIGHT_REQUIRE(item_uses == uses_before + 1 && secondary_starts == starts_before,
                  "duplicate mouse-first delivery consumes once");

    // 等过 220 毫秒的分界。开镜以后再松手，兜里的汽水得还在。
    uses_before = item_uses;
    starts_before = secondary_starts;
    stops_before = secondary_stops;
    key(1, 242, "");
    Sleep(240);
    redraw(0, 0);
    redraw(0, 0);
    RIGHT_REQUIRE(secondary_starts == starts_before + 1, "key-only hold starts native secondary once");
    key(0, 242, "");
    key(0, 242, "");
    RIGHT_REQUIRE(item_uses == uses_before && secondary_stops == stops_before + 1,
                  "key-only hold releases aim without using item");
    uses_before = item_uses;
    starts_before = secondary_starts;
    stops_before = secondary_stops;
    mouse_event(2);
    Sleep(240);
    redraw(0, 0);
    mouse_event(2);
    redraw(0, 0);
    RIGHT_REQUIRE(secondary_starts == starts_before + 1, "mouse-bit-only hold starts native secondary once");
    mouse_event(0);
    mouse_event(0);
    RIGHT_REQUIRE(item_uses == uses_before && secondary_stops == stops_before + 1,
                  "mouse-bit-only hold releases aim without using item");
    uses_before = item_uses;
    starts_before = secondary_starts;
    stops_before = secondary_stops;
    mouse_event(2);
    key(1, 242, "");
    Sleep(240);
    redraw(0, 0);
    key(1, 242, "");
    mouse_event(2);
    redraw(0, 0);
    key(0, 242, "");
    mouse_event(0);
    RIGHT_REQUIRE(item_uses == uses_before && secondary_starts == starts_before + 1 &&
                      secondary_stops == stops_before + 1,
                  "duplicate held delivery starts and stops aim once");
    uses_before = item_uses;
    starts_before = secondary_starts;
    key(1, 242, "");
    mouse_event(2);
    send_baldi("P|1");
    key(0, 242, "");
    mouse_event(0);
    send_baldi("P|0");
    redraw(0, 0);
    RIGHT_REQUIRE(item_uses == uses_before && secondary_starts == starts_before,
                  "pause cancels pending short click without item use");
    uses_before = item_uses;
    starts_before = secondary_starts;
    mouse_event(2);
    Sleep(240);
    redraw(0, 0);
    stops_before = secondary_stops;
    send_baldi("M|1|3|4|0|0|0|0|0");
    RIGHT_REQUIRE(secondary_starts == starts_before + 1 && secondary_stops > stops_before,
                  "notebook immediately releases active aim");
    key(0, 242, "");
    mouse_event(0);
    send_baldi("C");
    redraw(0, 0);
    RIGHT_REQUIRE(item_uses == uses_before, "notebook cancellation never consumes an item");
    uses_before = item_uses;
    starts_before = secondary_starts;
    send_baldi("M|1|3|4|0|0|0|0|0");
    mouse_event(2);
    key(1, 242, "");
    send_baldi("C");
    mouse_event(2);
    Sleep(240);
    redraw(0, 0);
    mouse_event(0);
    key(0, 242, "");
    RIGHT_REQUIRE(item_uses == uses_before && secondary_starts == starts_before,
                  "button held through modal close waits for a fresh press");
    printf(
        "PASS right-click delivery: %d checks (key-only, mouse-bit-only, duplicate, hold, modal cancellation)\n",
        rightclick_checks);

    // 直接查 SPR 句柄、帧号和出场顺序。静止、说话、皱眉都在同一块小屏上。
    send_baldi("M|1|3|4|0|0|0|0|0");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") == 0 && sprite_event("math_baldi") < 0,
                   "normal math without speech uses original idle face");
    RENDER_REQUIRE(sprite_rect("math_angry", 132, 284, 88, 88),
                   "math face preserves official feed rectangle");
    RENDER_REQUIRE(sprite_event("math_angry") < sprite_event("thinkpad") &&
                       sprite_event("thinkpad") < sprite_event("math_key_7"),
                   "math feed behind transparent device frame and buttons above frame");
    RENDER_REQUIRE(sprite_rect("thinkpad", 0, 0, 640, 480) && sprite_rect("math_ok", 478, 293, 124, 124),
                   "original fullscreen device and OK placement");
    send_baldi("A|1000");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_baldi") >= 0 && sprite_frame("math_baldi") < 24 &&
                       sprite_event("math_angry") < 0,
                   "math speech switches to original 24-frame talking clip");
    Sleep(130);
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_baldi") > 0 && sprite_frame("math_baldi") < 24,
                   "math speech animation advances with elapsed time");
    send_baldi("A|0");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") == 0 && sprite_event("math_baldi") < 0,
                   "speech cancellation returns to original idle face");
    send_baldi("A|80");
    Sleep(130);
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") == 0 && sprite_event("math_baldi") < 0,
                   "speech duration expiry returns to original idle face");
    send_baldi("M|2|3|4|0|0|1|1|0");
    Sleep(130);
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") > 0 && sprite_frame("math_angry") < 71,
                   "wrong answer advances original frown at half speed");
    Sleep(2500);
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") == 71,
                   "frown stops on original final frame rather than looping");
    send_baldi("M|3|3|4|2|0|3|2|0");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_event("math_angry") < 0 && sprite_event("math_baldi") < 0,
                   "hidden feedback mode draws no Baldi portrait");
    send_baldi("M|1|3|4|0|0|0|0|0");
    send_baldi("A|1000");
    send_baldi("C");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_event("math_angry") < 0 && sprite_event("math_baldi") < 0 &&
                       sprite_event("thinkpad") < 0,
                   "closing notebook removes device and face rendering");
    send_baldi("M|1|3|4|0|0|0|0|0");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("math_angry") == 0 && sprite_event("math_baldi") < 0,
                   "new notebook cannot inherit previous speech animation");
    send_baldi("C");
    send_baldi("J|1|2|200|100|0|10|1000");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("jump_rope") == 0 && sprite_rect("jump_rope", 0, 0, 640, 480),
                   "waiting rope uses original fullscreen initial frame");
    send_baldi("J|1|2|0|500|0|10|1000");
    capture_reset();
    redraw(0, 0);
    RENDER_REQUIRE(sprite_frame("jump_rope") >= 7 && sprite_frame("jump_rope") <= 8,
                   "rope animation follows crossing time instead of jump count");
    send_baldi("J|0|0|0|0|0|0|0");

    // 红色选中底先画，三个图标居中间，绿框最后盖上去。
    {
        int selected;
        char inventory[80];
        for (selected = 0; selected < 3; selected++) {
            int selected_event, first_item, second_item, third_item, frame_event;
            snprintf(inventory, sizeof(inventory), "H|1|2|100|%d|1|2|3|0|0", selected);
            send_baldi(inventory);
            capture_reset();
            redraw(0, 0);
            selected_event = fill_event(530 + selected * 40, 0, 30, 50, 255, 0, 0, 255);
            first_item = sprite_event("hud_item1");
            second_item = sprite_event("hud_item2");
            third_item = sprite_event("hud_item3");
            frame_event = sprite_event("item_slots");
            RENDER_REQUIRE(selected_event >= 0 && first_item > selected_event &&
                               second_item > selected_event && third_item > selected_event &&
                               frame_event > first_item && frame_event > second_item &&
                               frame_event > third_item,
                           "selected inventory slot stays behind icons and original green frame");
        }
    }
    RENDER_REQUIRE(sprite_rect("item_slots", 512, 0, 128, 67) && sprite_rect("hud_item1", 532, 8, 32, 32) &&
                       sprite_rect("hud_item2", 570, 10, 32, 32) && sprite_rect("hud_item3", 608, 10, 32, 32),
                   "all inventory rectangles match the original right-top hierarchy");
    printf(
        "PASS native render regression: %d checks (portrait timing, hidden/close, hierarchy, rope timing, inventory layers)\n",
        render_checks);
#include "keypad_checks.inc"
#include "stamina_checks.inc"
    send_baldi("M|1|3|4|0|0|0|0|0");
    redraw(0, 0);
    REQUIRE(draws > 5, "M draw");
    key(1, '3', "");
    key(1, '7', "");
    key(1, 13, "");
    REQUIRE(strstr(last_command, "baldi_answer \"37\"") != NULL, "typed answer");
    send_baldi("C");
    send_baldi("J|1|2|200|100|0|10|1000");
    redraw(0, 0);
    send_baldi("P|1");
    redraw(0, 0);
    send_baldi("P|0");
    send_baldi("G|3");
    redraw(0, 0);
    send_baldi("W|0|7|123");
    redraw(0, 0);

    // 巴迪先突脸，随后 CS 接管死亡画面。中途插入一次状态刷新，别让老师重新扑一遍。
    send_baldi("C");
    send_baldi("P|0");
    send_baldi("H|2|2|100|0|5|6|0|0|0");
    send_baldi("L|1");
    capture_reset();
    redraw(0, 0);
    REQUIRE(sprite_frame("baldi") == 0 && sprite_event("item_slots") < 0 && sprite_event("jump_rope") < 0,
            "capture shows chase sprite and suppresses inventory and rope");
    Sleep(185);
    send_baldi("H|2|2|100|0|5|6|0|0|0");
    send_baldi("J|1|2|0|0|0|5|0");
    capture_reset();
    redraw(0, 0);
    REQUIRE(sprite_rect("baldi", -184, -240, 1272, 3072),
            "zoom completes and stays centered despite periodic status");
    {
        int before = commands;
        key(1, 'y', "");
        key(1, 'n', "");
        key(1, 27, "");
        REQUIRE(before == commands, "capture cannot be skipped by game-over shortcuts");
    }
    send_baldi("L|2");
    send_baldi("H|2|2|100|0|5|6|0|0|0");
    send_baldi("J|1|2|0|0|0|5|0");
    capture_reset();
    REQUIRE(redraw(0, 0) == 73 && draw_event_count == 0,
            "native death forwards original redraw without any overlay");
    send_baldi("H|1|0|100|0|0|0|0|0|0");
    send_baldi("J|0|0|0|0|0|0|0");
    capture_reset();
    redraw(0, 0);
    REQUIRE(sprite_event("item_slots") >= 0 && sprite_event("baldi") < 0, "new run starts with clean HUD");
    printf("PASS capture sequence: 5 checks (face, zoom, input, native death, reset)\n");
#include "classic_checks.inc"
#include "native_panel_checks.inc"
#include "pause_checks.inc"
    REQUIRE(images >= 20, "client sprites loaded");
    REQUIRE(trans_modes > 0 && normal_modes > 0, "sprite alpha render mode restored");

    // 下面从 HUD 切到主菜单。只模拟引擎接口，开图命令记下来就行。
    menu = LoadLibraryA(argc > 1 ? "cstrike\\menu.dll" : "menu.dll");
    REQUIRE(menu, "menu LoadLibrary");
    memset(&api, 0, sizeof(api));
    memset(&global, 0, sizeof(global));
    global.scrWidth = 640;
    global.scrHeight = 480;
    api.pfnPIC_Load = pic_load;
    api.pfnPIC_Free = pic_free;
    api.pfnPIC_Set = pic_set;
    api.pfnPIC_Draw = pic_draw;
    api.pfnPIC_DrawTrans = pic_draw;
    api.pfnFillRGBA = menu_fill;
    api.pfnDrawConsoleString = menu_text;
    api.pfnDrawSetTextColor = menu_color;
    api.pfnClientCmd = menu_command;
    api.pfnSetKeyDest = key_dest;
    api.pfnClientInGame = in_game;
    api.pfnPlayLocalSound = menu_sound;
    REQUIRE(((get_menu_t)GetProcAddress(menu, "GetMenuAPI"))(&ui, &api, &global), "GetMenuAPI");
    ui.pfnInit();
    ui.pfnSetActiveMenu(1);
    ui.pfnRedraw(0);
    LOAD_CHECK(warning_seen == 1 && menu_sounds == 0, "startup warning before music");
    ui.pfnKeyEvent(13, 1);
    ui.pfnKeyEvent(13, 0);
    ui.pfnRedraw(0);
    LOAD_CHECK(warning_seen == 1 && menu_sounds == 2, "one key dismisses warning only");
    REQUIRE(menu_draws > 0, "menu title redraw");
    REQUIRE(menu_sounds == 2, "original title audio sources");
    ui.pfnMouseMove(500, 365);
    ui.pfnKeyEvent(241, 1);
    ui.pfnMouseMove(100, 80);
    ui.pfnKeyEvent(241, 1);
    spin_seen = -1;
    load_letters = 0;
    ui.pfnRedraw(0);
    LOAD_CHECK(map_count == 0 && spin_seen == 0 && spin_side == 166 && spin_x == 237 && spin_y == 157 &&
                   load_letters == 4,
               "centered loading before blocking command");
    ui.pfnKeyEvent(13, 1);
    Sleep(130);
    ui.pfnRedraw(0);
    LOAD_CHECK(spin_seen > 0 && map_count == 0, "spin advances before load");
    Sleep(410);
    ui.pfnRedraw(0);
    ui.pfnRedraw(0);
    LOAD_CHECK(queued_map && map_count == 1, "only one deferred map despite input");
    CLASSIC(!strcmp(last_command, "setinfo baldi_mode story\nmap baldi_original\n"), "story mode before map");
    ui.pfnSetActiveMenu(0);
    global.scrWidth = 1280;
    global.scrHeight = 720;
    ui.pfnRedraw(0);
    LOAD_CHECK(spin_side == 332 && spin_x == 474 && spin_y == 194,
               "loading centered on widescreen while connecting");
    playing = 1;
    spin_seen = -1;
    ui.pfnRedraw(0);
    LOAD_CHECK(spin_seen < 0, "active gameplay clears loading");
    {
        int before = commands, painted = menu_draws, sounds = menu_sounds;
        ui.pfnSetActiveMenu(1);
        PAUSE_TEST(commands == before + 1 && !strcmp(last_command, "baldi_pause\n"),
                   "engine in-game menu routes to Classic pause");
        PAUSE_TEST(!ui.pfnIsVisible() && last_dest == 1, "keep the HUD in charge of Esc");
        ui.pfnRedraw(0);
        ui.pfnKeyEvent(27, 1);
        ui.pfnKeyEvent(27, 0);
        PAUSE_TEST(menu_draws == painted && commands == before + 1 && menu_sounds == sounds,
                   "no secondary pause page or title sound");
    }
    playing = 0;
    global.scrWidth = 640;
    global.scrHeight = 480;
    {
        int before = menu_sounds;
        ui.pfnSetActiveMenu(1);
        PAUSE_TEST(ui.pfnIsVisible() && last_dest == 2, "the main menu takes over after disconnect");
        ui.pfnRedraw(0);
        ui.pfnSetActiveMenu(0);
        LOAD_CHECK(menu_sounds == before, "transient map-change menu stays silent");
    }
    printf("PASS classic pause: %d checks (layout, clips, mouse, keyboard, modal focus, menu routing)\n",
           pause_checks);

    // 无尽模式玩完再选故事模式，别把上局的设置带过去。
    ui.pfnSetActiveMenu(1);
    ui.pfnMouseMove(500, 365);
    ui.pfnKeyEvent(241, 1);
    ui.pfnMouseMove(100, 350);
    ui.pfnKeyEvent(241, 1);
    ui.pfnRedraw(0);
    Sleep(525);
    ui.pfnRedraw(0);
    LOAD_CHECK(map_count == 2 && queued_map && spin_seen >= 0 && warning_seen == 1,
               "endless also loads without repeated startup");
    CLASSIC(!strcmp(last_command, "setinfo baldi_mode endless\nmap baldi_original\n"),
            "endless mode before map");
    ui.pfnSetActiveMenu(1);
    ui.pfnMouseMove(500, 365);
    ui.pfnKeyEvent(241, 1);
    ui.pfnMouseMove(100, 80);
    ui.pfnKeyEvent(241, 1);
    ui.pfnRedraw(0);
    Sleep(525);
    ui.pfnRedraw(0);
    CLASSIC(!strcmp(last_command, "setinfo baldi_mode story\nmap baldi_original\n"),
            "story overrides previous endless");
    send_baldi("D|1");
    capture_reset();
    redraw(0, 0);
    LOAD_CHECK(sprite_rect("load_spin", 237, 157, 166, 166) && text_at(209, "LOAD") &&
                   sprite_event("item_slots") < 0,
               "loading on active changelevel");
    send_baldi("H|1|0|100|0|0|0|0|0|0|-1");
    capture_reset();
    redraw(0, 0);
    LOAD_CHECK(sprite_event("load_spin") < 0 && sprite_event("item_slots") >= 0,
               "map ready restores game HUD");
    printf("PASS loading: %d checks (warning, spin, delayed map, aspect, changelevel, HUD)\n", load_checks);
    printf("PASS classic scenes: %d checks (Fliparoo, cheats, Results, rare, exits, hidden scenes, modes)\n",
           classic_checks);
    printf("PASS proxy/menu mock: sprites=%d draw=%d menu_draw=%d answer+story commands=%d\n", images, draws,
           menu_draws, commands);
    return 0;
}
