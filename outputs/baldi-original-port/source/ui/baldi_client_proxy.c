/* GoldSrc 的 32 位 client.dll。这里接管学校的界面和输入，其他导出由 DEF
 * 原样转给本机的 client_cs16.dll。界面图来自玩家本地的 Baldi Classic，
 * 转换时按 GoldSrc 的调色板格式保存。 */

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "../original-fonts/comic-metrics.h"
#include "loading.h"

#define EXPORT __declspec(dllexport)
#define MAX_ENGINE_POINTERS 160
#define K_BACKSPACE 8
#define K_BACKSPACE_GOLDSRC 127
#define K_ENTER 13
#define K_ESCAPE 27
#define K_PAUSE 255
#define K_KP_ENTER 169
#define K_KP_MINUS 173
#define K_MOUSE1 241
#define K_MOUSE2 242
#define SECONDARY_HOLD_MS 220
#define GL_SRC_ALPHA 770
#define GL_ONE_MINUS_SRC_ALPHA 771

typedef struct {
    int iSize, iWidth, iHeight, iFlags, iCharHeight;
    short charWidths[256];
} screeninfo_t;

typedef struct {
    int left, right, top, bottom;
} rect_t;

typedef int(__cdecl *msg_hook_t)(const char *, int, void *);
typedef void *(__cdecl *spr_load_t)(const char *);
typedef void(__cdecl *spr_set_t)(void *, int, int, int);
typedef void(__cdecl *spr_draw_generic_t)(int, int, int, const rect_t *, int, int, int, int);
typedef void(__cdecl *clip_t)(int, int, int, int);
typedef void(__cdecl *unclip_t)(void);
typedef void(__cdecl *fill_t)(int, int, int, int, int, int, int, int);
typedef int(__cdecl *screen_t)(screeninfo_t *);
typedef int(__cdecl *hook_t)(const char *, msg_hook_t);
typedef int(__cdecl *cmd_t)(const char *);
typedef int(__cdecl *text_t)(int, int, char *);
typedef void(__cdecl *color_t)(float, float, float);
typedef void(__cdecl *cvar_t)(const char *, float);
typedef float(__cdecl *cvar_get_t)(const char *);
typedef void(__cdecl *mouse_pos_t)(int *, int *);
typedef void(__cdecl *mouse_enable_t)(int);

typedef struct {
    int version;
    void(__cdecl *RenderMode)(int);
} triapi_t;

// 函数表下标对照 Xash3D 的 engine/cdll_int.h，CLDLL_INTERFACE_VERSION 7。
enum {
    E_SPR_LOAD = 0,
    E_SPR_SET = 4,
    E_CLIP = 8,
    E_UNCLIP = 9,
    E_FILL = 11,
    E_SCREEN = 12,
    E_CVAR_GET = 15,
    E_HOOK = 18,
    E_CMD = 20,
    E_TEXT = 27,
    E_COLOR = 28,
    E_CVAR_VALUE = 37,
    E_MOUSE_POSITION = 49,
    E_TRI_API = 82,
    E_MOUSE_ENABLE = 100,
    E_SPR_GENERIC = 112,
    E_FILL_BLEND = 130
};

static void **engine;
static HMODULE original;
static HMODULE self_module;
static unsigned logged_receipt, logged_draw;
static int screen_w = 640, screen_h = 480;
static int state = 0, books = 0, stamina = 100, slot = 0, items[3], mode = 0;
static int math_active = 0, problem = 1, math_a = 0, math_b = 0, math_op = 0;
static int correct_mask = 0, wrong_mask = 0, face_mode = 0, feedback = 0;
static int gameover_image = -1, pause_active = 0;
static int flip_view, hidden_scene, cheat_text, menu_requested;
static int last_mode = -1;
// K 只告诉我们 CS 购买菜单开没开，画菜单还是 CS16Client 的活。
static int native_buy, pause_keys;

enum { QUIT_YES, QUIT_NO, QUIT_NONE = -1 };

static int pause_hover = QUIT_NONE, pause_pressed = QUIT_NONE, pause_answered;
static DWORD pause_hover_start;
static float prior_crosshair;
static int results_pending, results_drawn;
static int loading_hud;
static DWORD loading_tick;
static int rope = 0, jumps = 0, rope_wait = 0, rope_pos = 0, jump_height = 0, detention = 0, boots = 0;

enum { CAPTURE_NONE, CAPTURE_FACE, CAPTURE_DEATH, CAPTURE_RARE, CAPTURE_RARE_ZOOM };

static int capture_phase;
static DWORD capture_started;
static void *capture_sprite;
static int mouse_buttons = 0;
static int math_pressed = -1;
static int secondary_down, secondary_aim;
static DWORD secondary_started, rope_received;
static DWORD face_talk_started, face_talk_until, face_angry_started;
static int mouse_saved = 0;
static float prior_mouse_ignore = 0.0f;
static char answer[16];
static int answer_len = 0;

typedef enum {
    CURSOR,
    SLOTS,
    THINKPAD,
    MATH_OK,
    MATH_CHECK,
    MATH_X,
    MATH_WOW,
    MATH_WHAT,
    MATH_BAD,
    MATH_BALDI,
    MATH_ANGRY,
    JUMP_ROPE,
    PAUSE,
    WIN,
    GAMEOVER0,
    GAMEOVER1,
    GAMEOVER2,
    GAMEOVER3,
    GAMEOVER4,
    GAMEOVER5,
    FONT_COMIC,
    MATH_KEY_0,
    MATH_KEY_1,
    MATH_KEY_2,
    MATH_KEY_3,
    MATH_KEY_4,
    MATH_KEY_5,
    MATH_KEY_6,
    MATH_KEY_7,
    MATH_KEY_8,
    MATH_KEY_9,
    MATH_KEY_CLEAR,
    MATH_KEY_MINUS,
    LOAD_SPIN,
    PAUSE_YES,
    PAUSE_NO,
    SPR_COUNT
} sprite_id;

static const char *const sprite_names[SPR_COUNT] = {
    "cursor",     "item_slots", "thinkpad",   "math_ok",        "math_check",     "math_x",     "math_wow",
    "math_what",  "math_bad",   "math_baldi", "math_angry",     "jump_rope",      "pause",      "win",
    "gameover_0", "gameover_1", "gameover_2", "gameover_3",     "gameover_4",     "gameover_5", "font_comic",
    "math_key_0", "math_key_1", "math_key_2", "math_key_3",     "math_key_4",     "math_key_5", "math_key_6",
    "math_key_7", "math_key_8", "math_key_9", "math_key_clear", "math_key_minus", "load_spin",  "pause_yes",
    "pause_no"};
static void *sprites[SPR_COUNT];
static void *item_sprites[11];

static void log_event(const char *line) {
    FILE *f = fopen("baldi-ui.log", "a");
    if (f) {
        fprintf(f, "client: %s\n", line);
        fclose(f);
    }
}

static void *resolve(const char *name) {
    char path[MAX_PATH];
    char *sep;
    if (!original) {
        if (!GetModuleFileNameA(self_module, path, sizeof(path))) return NULL;
        sep = strrchr(path, '\\');
        if (!sep) return NULL;
        strcpy(sep + 1, "client_cs16.dll");
        original = LoadLibraryA(path);
        if (!original) log_event("client_cs16.dll load failed");
    }
    return original ? (void *)GetProcAddress(original, name) : NULL;
}

#define ENGINE(type, index) ((type)(engine ? engine[index] : NULL))

static int value(const char *s) {
    return s ? atoi(s) : 0;
}

static int field(char **parts, int count, int n) {
    return n < count ? value(parts[n]) : 0;
}

static void clientcmd(const char *command) {
    cmd_t cmd = ENGINE(cmd_t, E_CMD);
    if (cmd) cmd(command);
}

// 右键刚按下时还猜不出是瞄准还是用道具。只在按住满 220 毫秒时把它交给 CS。
static void cancel_secondary(void) {
    if (secondary_aim) clientcmd("-attack2\n");
    secondary_down = 0;
    secondary_aim = 0;
}

static void update_secondary(void) {
    if (!secondary_down || secondary_aim) return;
    if ((DWORD)(GetTickCount() - secondary_started) < SECONDARY_HOLD_MS) return;
    secondary_aim = 1;
    clientcmd("+attack2\n");
}

static void secondary_key(int down) {
    if (down) {
        if (secondary_down) return;
        secondary_down = 1;
        secondary_aim = 0;
        secondary_started = GetTickCount();
        return;
    }
    if (!secondary_down) return;
    // 帧率低时，松手可能比下一次重绘还早，最后再看一眼按了多久。
    update_secondary();
    if (secondary_aim)
        clientcmd("-attack2\n");
    else
        clientcmd("baldi_useitem\n");
    secondary_down = secondary_aim = 0;
}

// 合上本子时不一定还能收到之前的松键事件。打开前先松手，免得巴迪讲题时枪还在响。
static void release_game_keys(void) {
    static const char *const commands[] = {"-attack\n",   "-attack2\n",   "-forward\n", "-back\n",
                                           "-moveleft\n", "-moveright\n", "-jump\n",    "-duck\n",
                                           "-speed\n",    "-baldi_run\n"};
    unsigned int i;
    cancel_secondary();
    for (i = 0; i < sizeof(commands) / sizeof(commands[0]); i++)
        clientcmd(commands[i]);
}

static void refresh_screen(void) {
    screen_t get = ENGINE(screen_t, E_SCREEN);
    screeninfo_t info;
    memset(&info, 0, sizeof(info));
    info.iSize = sizeof(info);
    if (get && get(&info) && info.iWidth > 0 && info.iHeight > 0) {
        screen_w = info.iWidth;
        screen_h = info.iHeight;
    }
}

static int sx(int v) {
    return v * screen_w / 640;
}

static int sy(int v) {
    return v * screen_h / 480;
}

static void solid(int x, int y, int w, int h, int r, int g, int b, int a) {
    fill_t fill = ENGINE(fill_t, E_FILL_BLEND);
    if (fill) fill(x, y, w, h, r, g, b, a);
}

static void sprite_mode(int mode) {
    triapi_t *api = ENGINE(triapi_t *, E_TRI_API);
    if (api && api->RenderMode) api->RenderMode(mode);
}

static void words_scaled(int x, int y, const char *str, int r, int g, int b, int point_size,
                         int match_width) {
    text_t draw = ENGINE(text_t, E_TEXT);
    color_t color = ENGINE(color_t, E_COLOR);
    spr_set_t set = ENGINE(spr_set_t, E_SPR_SET);
    spr_draw_generic_t glyph = ENGINE(spr_draw_generic_t, E_SPR_GENERIC);
    const unsigned char *p = (const unsigned char *)str;
    float pen = (float)x;
    if (sprites[FONT_COMIC] && set && glyph) {
        sprite_mode(2); /* Xash 忽略 SPR_DrawGeneric 的混合参数，得手动切成 kRenderTransTexture。 */
        for (; *p; p++)
            if (*p >= BALDI_FONT_FIRST && *p <= BALDI_FONT_LAST) {
                int index = *p - BALDI_FONT_FIRST;
                set(sprites[FONT_COMIC], r, g, b);
                glyph(index, (int)(pen - sx(BALDI_FONT_LEFT * point_size / 24.0f)), y, NULL, GL_SRC_ALPHA,
                      GL_ONE_MINUS_SRC_ALPHA, sx(BALDI_FONT_WIDTH * point_size / 24.0f),
                      match_width ? sx(BALDI_FONT_HEIGHT * point_size / 24.0f)
                                  : sy(BALDI_FONT_HEIGHT * point_size / 24.0f));
                float advance = baldi_font_advance[index] * point_size / 24.0f;
                pen += match_width ? advance * screen_w / 640.0f : sx(advance);
            }
        sprite_mode(0);
    } else {
        if (color) color(r / 255.0f, g / 255.0f, b / 255.0f);
        if (draw) draw(x, y, (char *)str);
    }
}

static void words_size(int x, int y, const char *str, int r, int g, int b, int point_size) {
    words_scaled(x, y, str, r, g, b, point_size, 0);
}

static void words(int x, int y, const char *str, int r, int g, int b) {
    words_size(x, y, str, r, g, b, 18);
}

static void set_math_mouse(int active) {
    cvar_get_t get = ENGINE(cvar_get_t, E_CVAR_GET);
    cvar_t set = ENGINE(cvar_t, E_CVAR_VALUE);
    mouse_enable_t enable = ENGINE(mouse_enable_t, E_MOUSE_ENABLE);
    if (!active) math_pressed = -1;
    if (active && !mouse_saved) {
        prior_mouse_ignore = get ? get("m_ignore") : 0.0f;
        mouse_saved = 1;
        if (set) set("m_ignore", 1.0f);
        if (enable) enable(0);
    } else if (!active && mouse_saved) {
        if (set) set("m_ignore", prior_mouse_ignore);
        if (enable) enable(1);
        mouse_saved = 0;
    }
}

static void blit(void *sprite, int frame, int x, int y, int w, int h) {
    spr_set_t set = ENGINE(spr_set_t, E_SPR_SET);
    spr_draw_generic_t draw = ENGINE(spr_draw_generic_t, E_SPR_GENERIC);
    if (!sprite || !set || !draw) return;
    sprite_mode(2);
    set(sprite, 255, 255, 255);
    draw(frame, x, y, NULL, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, w, h);
    sprite_mode(0);
}

static void art(sprite_id id, int frame, int x, int y, int w, int h) {
    blit(sprites[id], frame, sx(x), sy(y), sx(w), sy(h));
}

static void draw_cursor(void) {
    mouse_pos_t get = ENGINE(mouse_pos_t, E_MOUSE_POSITION);
    int x = 0, y = 0;
    if (get) {
        get(&x, &y);
        blit(sprites[CURSOR], 0, x, y, sx(48), pause_active ? sx(48) : sy(48));
    }
}

static void answer_send(void) {
    char command[48];
    if (!math_active || problem > 3) return;
    math_pressed = -1;
    snprintf(command, sizeof(command), "baldi_answer \"%s\"\n", answer);
    clientcmd(command);
    answer_len = 0;
    answer[0] = 0;
}

static void answer_char(char ch) {
    if (answer_len < 10) {
        answer[answer_len++] = ch;
        answer[answer_len] = 0;
    }
}

// MathGame 的四行三列按键，底下还有个 OK。
// 按边界分别缩放，画图和点选共用同一个框。要是先取整再累加，点 7 可能给你来个 8。
static const sprite_id math_keys[] = {MATH_KEY_7, MATH_KEY_8,     MATH_KEY_9, MATH_KEY_4, MATH_KEY_5,
                                      MATH_KEY_6, MATH_KEY_1,     MATH_KEY_2, MATH_KEY_3, MATH_KEY_CLEAR,
                                      MATH_KEY_0, MATH_KEY_MINUS, MATH_OK};

enum { MATH_KEY_COUNT = sizeof(math_keys) / sizeof(math_keys[0]) };

static rect_t math_rect(int key_index) {
    static const int column_edges[] = {478, 519, 560, 601}, row_edges[] = {130, 171, 211, 252, 293};
    int row = key_index / 3, col = key_index % 3;
    if (math_keys[key_index] == MATH_OK) return (rect_t){sx(478), sx(602), sy(293), sy(417)};
    return (rect_t){sx(column_edges[col]), sx(column_edges[col + 1]), sy(row_edges[row]),
                    sy(row_edges[row + 1])};
}

static int math_hover(void) {
    mouse_pos_t get = ENGINE(mouse_pos_t, E_MOUSE_POSITION);
    int x, y, i;
    if (!get || !math_active || pause_active || problem > 3) return -1;
    get(&x, &y);
    for (i = 0; i < MATH_KEY_COUNT; i++) {
        rect_t r = math_rect(i);
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return i;
    }
    return -1;
}

static void math_mouse(int down) {
    int key_index;
    // Xash 有时把一次点击从两个回调都报过来。按一下 6 就够了，别替玩家凑成 66。
    if (!!(mouse_buttons & 1) == !!down) return;
    // 调整窗口后可能先收到点击，再收到重绘。
    refresh_screen();
    key_index = math_hover();
    if (down) {
        mouse_buttons |= 1;
        math_pressed = key_index;
        return;
    }
    mouse_buttons &= ~1;
    if (key_index < 0 || key_index != math_pressed) {
        math_pressed = -1;
        return;
    }
    math_pressed = -1;
    switch (math_keys[key_index]) {
        case MATH_OK:
            answer_send();
            break;
        case MATH_KEY_CLEAR:
            answer_len = 0;
            answer[0] = 0;
            break;
        case MATH_KEY_MINUS:
            answer_char('-');
            break;
        default:
            answer_char((char)('0' + math_keys[key_index] - MATH_KEY_0));
            break;
    }
}

// P 包一到就切暂停，漏掉了还有定时来的 H 包补上。
// 状态没变就别重置，免得玩家按住按钮时被打断。
static void set_pause(int on) {
    cvar_get_t get = ENGINE(cvar_get_t, E_CVAR_GET);
    cvar_t set = ENGINE(cvar_t, E_CVAR_VALUE);
    if (on == pause_active) return;
    pause_active = on;
    pause_pressed = pause_hover = QUIT_NONE;
    pause_answered = 0;
    if (on) {
        math_pressed = -1;
        release_game_keys();
        if (get && set) {
            prior_crosshair = get("crosshair");
            set("crosshair", 0.0f);
        }
    } else if (get && set)
        set("crosshair", prior_crosshair);
    set_math_mouse(on || math_active);
}

static int __cdecl on_baldi_ui(const char *name, int size, void *payload) {
    char text[384], *parts[16], *cursor;
    int count = 0, i, payload_len;
    (void)name;
    if (!payload || size < 1) return 1;
    payload_len = size < (int)sizeof(text) - 1 ? size : (int)sizeof(text) - 1;
    memcpy(text, payload, payload_len);
    text[payload_len] = 0;
    parts[count++] = text;
    for (cursor = text; *cursor && count < 16; ++cursor)
        if (*cursor == '|') {
            *cursor = 0;
            parts[count++] = cursor + 1;
        }
    switch (parts[0][0]) {
        case 'D':
            loading_hud = 2;
            loading_tick = GetTickCount();
            cancel_secondary();
            set_pause(0);
            set_math_mouse(0);
            break;
        case 'H':
            if (count < 10) break;
            {
                int next_state = field(parts, count, 1);
                if (next_state > 0) loading_hud = 0;
                if (next_state == 2 && state != 2) gameover_image = -1;
                if (next_state != 3) results_pending = results_drawn = 0;
                if (next_state != 2) capture_phase = CAPTURE_NONE;
                if (next_state == 1 && state != 1) menu_requested = 0;
                state = next_state;
                set_pause(next_state == 4);
            }
            books = field(parts, count, 2);
            stamina = field(parts, count, 3);
            slot = field(parts, count, 4);
            if (slot < 0) slot = 0;
            if (slot > 2) slot = 2;
            for (i = 0; i < 3; i++)
                items[i] = field(parts, count, 5 + i);
            // H 包第 8 项留给出口进度，按原来的下标读模式，HUD 不报进度和方向。
            mode = field(parts, count, 9);
            if (last_mode != mode) {
                log_event(mode ? "server mode endless" : "server mode story");
                last_mode = mode;
            }
            if (!(logged_receipt & 1)) {
                log_event("received first H");
                logged_receipt |= 1;
            }
            break;
        case 'K':
            native_buy = count == 2 && strcmp(parts[1], "1") == 0;
            if (native_buy) cancel_secondary();
            break;
        case 'M':
            if (count < 9) break;
            if (!math_active || problem != field(parts, count, 1)) math_pressed = -1;
            if (field(parts, count, 7) == 1 && (!math_active || face_mode != 1))
                face_angry_started = GetTickCount();
            if (!math_active) {
                face_talk_until = 0;
                release_game_keys();
                set_math_mouse(1);
            }
            math_active = 1;
            problem = field(parts, count, 1);
            math_a = field(parts, count, 2);
            math_b = field(parts, count, 3);
            math_op = field(parts, count, 4);
            correct_mask = field(parts, count, 5);
            wrong_mask = field(parts, count, 6);
            face_mode = field(parts, count, 7);
            feedback = field(parts, count, 8);
            if (!(logged_receipt & 2)) {
                log_event("received first M");
                logged_receipt |= 2;
            }
            break;
        case 'A': {
            // 一句话可能分几段送达。上一段没播完就续时，别让嘴型每次都从头跳。
            DWORD tick = GetTickCount();
            int duration = field(parts, count, 1);
            if (duration > 0) {
                if (!face_talk_until || (LONG)(face_talk_until - tick) <= 0) face_talk_started = tick;
                face_talk_until = tick + (DWORD)duration;
            } else
                face_talk_until = 0;
            if (!(logged_receipt & 8)) {
                log_event("received first A (math voice animation)");
                logged_receipt |= 8;
            }
            break;
        }
        case 'F':
            flip_view = field(parts, count, 1) == 1;
            break;
        case 'B': {
            int next = field(parts, count, 1);
            if (next < 0 || next > 2) break;
            hidden_scene = next;
            menu_requested = 0;
            if (next) {
                release_game_keys();
                math_active = flip_view = 0;
                set_pause(0);
                set_math_mouse(0);
            }
            break;
        }
        case 'T':
            cheat_text = field(parts, count, 1);
            break;
        case 'C':
            cheat_text = 0;
            face_talk_until = 0;
            math_active = 0;
            answer_len = 0;
            answer[0] = 0;
            set_math_mouse(pause_active);
            break;
        case 'P':
            set_pause(field(parts, count, 1) != 0);
            if (state == 1 || state == 4) state = pause_active ? 4 : 1;
            break;
        case 'L': {
            int next = field(parts, count, 1);
            if (next < CAPTURE_FACE || next > CAPTURE_RARE_ZOOM) break;
            if (next == CAPTURE_FACE && capture_phase != CAPTURE_FACE) {
                release_game_keys();
                capture_started = GetTickCount();
                logged_draw &= ~(32u | 64u);
            }
            capture_phase = next;
            state = 2;
            gameover_image = -1;
            math_active = 0;
            set_pause(0);
            set_math_mouse(0);
            break;
        }
        case 'G':
            capture_phase = CAPTURE_NONE;
            gameover_image = field(parts, count, 1);
            state = 2;
            math_active = 0;
            set_pause(0);
            set_math_mouse(0);
            break;
        case 'W':
            if (!results_pending && !results_drawn) {
                release_game_keys();
                results_pending = 1;
            }
            loading_hud = 0;
            state = 3;
            capture_phase = CAPTURE_NONE;
            hidden_scene = flip_view = math_active = 0;
            set_pause(0);
            menu_requested = 0;
            set_math_mouse(0);
            break;
        case 'J':
            rope_received = GetTickCount();
            rope = field(parts, count, 1);
            jumps = field(parts, count, 2);
            rope_wait = field(parts, count, 3);
            rope_pos = field(parts, count, 4);
            jump_height = field(parts, count, 5);
            detention = field(parts, count, 6);
            boots = field(parts, count, 7);
            if (!(logged_receipt & 4)) {
                log_event("received first J");
                logged_receipt |= 4;
            }
            break;
    }
    if (state != 1 || loading_hud || hidden_scene || math_active || pause_active || capture_phase ||
        menu_requested)
        native_buy = 0;
    return 1;
}

static const char *const item_names[11] = {"Nothing",
                                           "Energy flavored Zesty Bar",
                                           "Yellow Door Lock",
                                           "Principal's Keys",
                                           "BSODA",
                                           "Quarter",
                                           "Baldi Anti Hearing and Disorienting Tape",
                                           "Alarm Clock",
                                           "WD-NoSquee (Door Type)",
                                           "Safety Scissors",
                                           "Big Ol' Boots"};

static float word_width(const char *text, int point) {
    float result = 0;
    const unsigned char *p = (const unsigned char *)text;
    for (; *p; p++)
        if (*p >= BALDI_FONT_FIRST && *p <= BALDI_FONT_LAST)
            result += baldi_font_advance[*p - BALDI_FONT_FIRST] * point / 24.0f;
    return result;
}

static void draw_item_name(int item) {
    char lines[6][96] = {{0}}, word[96];
    int line_count = 1, word_len, i;
    const char *cursor = item_names[item >= 0 && item <= 10 ? item : 0];
    while (*cursor && line_count <= 6) {
        while (*cursor == ' ')
            cursor++;
        if (!*cursor) break;
        word_len = 0;
        while (*cursor && *cursor != ' ' && word_len < 95)
            word[word_len++] = *cursor++;
        word[word_len] = 0;
        char candidate[192];
        snprintf(candidate, sizeof(candidate), "%s%s%s", lines[line_count - 1],
                 lines[line_count - 1][0] ? " " : "", word);
        if (lines[line_count - 1][0] && word_width(candidate, 18) > 260 && line_count < 6) line_count++;
        if (lines[line_count - 1][0]) strcat(lines[line_count - 1], " ");
        strncat(lines[line_count - 1], word, 95 - strlen(lines[line_count - 1]));
    }
    for (i = 0; i < line_count; i++)
        words_size(sx(630 - (int)word_width(lines[i], 18)), sy(65 + i * 25), lines[i], 0, 0, 0, 18);
}

static void draw_stamina(void) {
    // level2 的 Hud 4490 / Slider 1391 跟画布宽度一起缩放，连纵坐标也用 sx。
    // 顶部居中的框是 160 × 20，红绿条只占中间一半高度。
    // Fill Area 和 Fill 的偏移刚好是 +5 和 -5，算到这里已经抵消了。
    int left = sx(240), width = sx(400) - left, top = sx(5), height = sx(15) - top;
    int percent = stamina < 0 ? 0 : (stamina > 100 ? 100 : stamina);
    int filled = (width * percent + 50) / 100;
    solid(left, top, width, height, 255, 0, 0, 255);
    if (filled > 0) solid(left, top, filled, height, 0, 255, 0, 255);
    // 跑到体力欠账（-5）时，服务端还会报一阵子 0。等它回正再撤提示。
    if (stamina <= 0) {
        const char *warning = "YOU NEED REST!";
        int x = (int)((screen_w - word_width(warning, 24) * screen_w / 640.0f) * 0.5f);
        words_scaled(x, sx(20), warning, 255, 0, 0, 24, 1);
    }
}

static void draw_hud(void) {
    char line[96];
    int i;
    // 白底只垫在三个孔后面，绿框外面还得能看见走廊。
    // 先铺红色选中底，再放带透明边的图标，最后盖绿框。
    solid(sx(530), sy(4), sx(638) - sx(530), sy(44) - sy(4), 255, 255, 255, 255);
    solid(sx(530 + slot * 40), 0, sx(30), sy(50), 255, 0, 0, 255);
    for (i = 0; i < 3; i++) {
        static const int icon_x[3] = {532, 570, 608}, icon_y[3] = {8, 10, 10};
        int item = items[i];
        if (item > 0 && item <= 10) blit(item_sprites[item], 0, sx(icon_x[i]), sy(icon_y[i]), sx(32), sy(32));
    }
    blit(sprites[SLOTS], 0, sx(512), 0, sx(128), sy(67));
    draw_item_name(items[slot]);
    if (mode)
        snprintf(line, sizeof(line), "%d Notebooks", books);
    else
        snprintf(line, sizeof(line), "%d/7 Notebooks", books);
    words(sx(10), sy(10), line, 0, 0, 0);
    draw_stamina();
    if (rope) {
        // HUD 用原版 Rope0031..0046，全屏 16 帧，每隔 1/15 秒换一张。
        // JumpRope_0..6 画的是跳绳女孩。用错了就变成她在你脸上转圈。
        int frame = 0;
        if (rope_wait <= 0 && rope_pos >= 0) {
            DWORD elapsed = (pause_active || math_active) ? 0 : GetTickCount() - rope_received;
            frame = (int)((1000 - rope_pos + (int)elapsed) * 15 / 1000);
            if (frame < 0) frame = 0;
            if (frame > 15) frame = 15;
        }
        art(JUMP_ROPE, frame, 0, 0, 640, 480);
        snprintf(line, sizeof(line), "%d/5", jumps);
        words_size(sx(296), sy(288), line, 0, 0, 0, 29);
    }
    if (detention > 0) {
        snprintf(line, sizeof(line), "Detention: %d", detention);
        words(sx(240), stamina <= 0 ? sx(60) : sy(36), line, 255, 0, 0);
    }
    if (boots > 0) {
        snprintf(line, sizeof(line), "Boots: %d", boots / 1000);
        words(sx(280), screen_h - sy(35), line, 255, 255, 255);
    }
    if (!(logged_draw & 1)) {
        log_event("draw first H branch");
        logged_draw |= 1;
    }
}

static void math_answer_text(void) {
    clip_t clip = ENGINE(clip_t, E_CLIP);
    unclip_t unclip = ENGINE(unclip_t, E_UNCLIP);
    float width = word_width(answer, 53);
    int x = 254;
    // 长答案向左滚，最近敲的数字留在屏幕里。发给服务端的还是整串。
    if (width > 180) x -= (int)(width - 180);
    if (clip) clip(sx(254), sy(290), sx(184), sy(62));
    if (answer[0])
        words_size(sx(x), sy(291), answer, 0, 0, 0, 53);
    else
        words_size(sx(254), sy(306), "ENTER ANSWER", 128, 128, 128, 22);
    if (unclip) unclip();
}

static void draw_math_face(void) {
    DWORD tick = GetTickCount();
    int frame;
    if (face_mode == 2) return;
    if (face_mode == 1) {
        // Frown 原片每秒 60 帧，Animator 设了半速。播到最后一帧就定住。
        frame = (int)((tick - face_angry_started) * 30 / 1000);
        if (frame > 71) frame = 71;
        art(MATH_ANGRY, frame, 132, 284, 88, 88);
    } else if (face_talk_until && (LONG)(face_talk_until - tick) > 0) {
        frame = (int)(((tick - face_talk_started) * 60 / 1000) % 24);
        art(MATH_BALDI, frame, 132, 284, 88, 88);
    } else
        art(MATH_ANGRY, 0, 132, 284, 88, 88);
}

static void draw_math(void) {
    char line[100];
    int i, hover = math_hover();
    solid(0, 0, screen_w, screen_h, 0, 0, 0, 255);
    // 按原版 MathGame 的层级，先把屏幕里的东西画完，再扣外壳。
    solid(sx(120), sy(140), sx(80), sy(128), 255, 255, 255, 255);
    solid(sx(198), sy(146), sx(280), sy(140), 255, 255, 255, 255);
    solid(sx(246), sy(285), sx(200), sy(72), 255, 255, 255, 255);
    draw_math_face();
    if (cheat_text == 1 || cheat_text == 2) {
        // MathGameScript.CheatText 会一直盖住后面的题，合上本子才消失。
        words_size(sx(208), sy(149), cheat_text == 1 ? "THIS IS WHERE" : "USE THESE TO", 0, 0, 0, 23);
        words_size(sx(208), sy(182), cheat_text == 1 ? "IT ALL BEGAN" : "STICK TO THE", 0, 0, 0, 23);
        if (cheat_text == 2) words_size(sx(208), sy(215), "CEILING!", 0, 0, 0, 23);
        if (problem <= 3) math_answer_text();
    } else if (problem <= 3) {
        snprintf(line, sizeof(line), "SOLVE MATH Q%d:", problem);
        words_size(sx(208), sy(146), line, 0, 0, 0, 24);
        if (math_op == 2) {
            // MathGameScript.NewProblem 故意把三道算式叠在一起。这题看不懂就对了。
            snprintf(line, sizeof(line), "%d+(%dX%d=", (math_a * 137 + 23) % 9999, (math_b * 761 + 13) % 9999,
                     (math_a * math_b + 97) % 9999);
            words_size(sx(208), sy(188), line, 0, 0, 0, 24);
            snprintf(line, sizeof(line), "(%d/%d)+%d=", (math_b * 159 + 7) % 9999, (math_a * 563 + 11) % 9999,
                     (math_b * math_b + 317) % 9999);
            words_size(sx(208), sy(192), line, 0, 0, 0, 24);
            snprintf(line, sizeof(line), "%d+(%dX%d=", (math_a * 53 + 113) % 9999,
                     (math_a + math_b * 19 + 47) % 9999, (math_b * 41 + 271) % 9999);
            words_size(sx(208), sy(196), line, 0, 0, 0, 24);
        } else {
            snprintf(line, sizeof(line), "%d%c%d=", math_a, math_op == 1 ? '-' : '+', math_b);
            words_size(sx(208), sy(212), line, 0, 0, 0, 24);
        }
        math_answer_text();
    } else {
        if (feedback == 1)
            words_size(sx(208), sy(150), "WOW! YOU EXIST!", 0, 0, 0, 24);
        else if (feedback == 2) {
            words_size(sx(208), sy(150), "I GET ANGRIER FOR", 0, 0, 0, 24);
            words_size(sx(208), sy(183), "EVERY PROBLEM YOU", 0, 0, 0, 24);
            words_size(sx(208), sy(216), "GET WRONG", 0, 0, 0, 24);
        } else if (feedback == 3) {
            words_size(sx(208), sy(150), "I HEAR EVERY DOOR", 0, 0, 0, 24);
            words_size(sx(208), sy(183), "YOU OPEN", 0, 0, 0, 24);
        } else if (feedback == 4) {
            words_size(sx(208), sy(150), "I HEAR MATH", 0, 0, 0, 24);
            words_size(sx(208), sy(183), "THAT BAD", 0, 0, 0, 24);
        } else if (feedback == 5) {
            words_size(sx(208), sy(150), "Keep up the good", 0, 0, 0, 24);
            words_size(sx(208), sy(183), "work or see me", 0, 0, 0, 24);
            words_size(sx(208), sy(216), "after class...", 0, 0, 0, 24);
        }
    }
    for (i = 0; i < 3; i++) {
        static const int check_y[3] = {139, 182, 229};
        static const int check_x[3] = {139, 135, 134};
        if (correct_mask & (1 << i)) art(MATH_CHECK, 0, check_x[i], check_y[i], 42, 42);
        if (wrong_mask & (1 << i)) art(MATH_X, 0, check_x[i], check_y[i], 42, 42);
    }
    // 外壳的透明孔露出屏幕，刚好挡住方形白底和老师头像的边。
    art(THINKPAD, 0, 0, 0, 640, 480);
    for (i = 0; i < MATH_KEY_COUNT; i++) {
        rect_t r = math_rect(i);
        // 原版悬停和按下用同一张图。
        blit(sprites[math_keys[i]], i == hover || i == math_pressed, r.left, r.top, r.right - r.left,
             r.bottom - r.top);
    }
    if (!(logged_draw & 2)) {
        log_event("draw first M branch");
        logged_draw |= 2;
    }
}

// 突脸用追逐图的第 0 帧，106 × 256 里脸的中心在 (42, 40)。
// 按屏幕高度等比放大，身子出画没关系。尖叫结束后服务端才让 CS 接手死亡动画。
static void draw_capture(DWORD elapsed) {
    float progress = elapsed >= 150 ? 1.0f : (float)elapsed / 150.0f;
    float zoom = 1.0f - (1.0f - progress) * (1.0f - progress);
    float scale = screen_h * (0.012f + 0.013f * zoom);
    int x = screen_w / 2 - (int)(42 * scale), y = screen_h / 2 - (int)(40 * scale);
    solid(0, 0, screen_w, screen_h, 0, 0, 0, elapsed >= 900 ? 255 : 55 + (int)(elapsed * 200 / 900));
    blit(capture_sprite, 0, x, y, (int)(106 * scale), (int)(256 * scale));
    if (capture_sprite && !(logged_draw & 32)) {
        log_event("draw L1 capture face");
        logged_draw |= 32;
    }
}

static void draw_end(void) {
    if (state == 2 && (capture_phase == CAPTURE_RARE || capture_phase == CAPTURE_RARE_ZOOM)) {
        // 原版 level3 的 Image 固定 400 × 400 像素，始终居中，不跟着分辨率缩放。
        int red = capture_phase == CAPTURE_RARE_ZOOM, side = red ? 2000 : 400;
        spr_set_t set = ENGINE(spr_set_t, E_SPR_SET);
        spr_draw_generic_t draw = ENGINE(spr_draw_generic_t, E_SPR_GENERIC);
        solid(0, 0, screen_w, screen_h, 0, 0, 0, 255);
        if (sprites[GAMEOVER5] && set && draw) {
            unsigned flag = red ? 256 : 128;
            sprite_mode(2);
            set(sprites[GAMEOVER5], 255, red ? 0 : 255, red ? 0 : 255);
            draw(0, (screen_w - side) / 2, (screen_h - side) / 2, NULL, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
                 side, side);
            sprite_mode(0);
            if (!(logged_draw & flag)) {
                log_event(red ? "draw rare 5x red" : "draw rare 1x");
                logged_draw |= flag;
            }
        }
    } else if (state == 2) {
        int id = gameover_image;
        if (id >= 0 && id <= 5) art((sprite_id)(GAMEOVER0 + id), 0, 0, 0, 640, 480);
    } else if (state == 3) {
        // 通关贺词已经印在图里了。
        int w = screen_w, h = screen_h;
        if (w * 3 > h * 4)
            w = h * 4 / 3;
        else
            h = w * 3 / 4;
        solid(0, 0, screen_w, screen_h, 255, 255, 255, 255);
        blit(sprites[WIN], 0, (screen_w - w) / 2, (screen_h - h) / 2, w, h);
        if (sprites[WIN] && results_pending) {
            results_pending = 0;
            results_drawn = 1;
            log_event("draw Results");
            clientcmd("baldi_results_ready\n");
        }
    }
    if (!(logged_draw & 8)) {
        log_event("draw first G/W branch");
        logged_draw |= 8;
    }
}

// 学校场景 level2 的 PauseMenu 按 800 × 600 画布的宽度缩放，锚在中心。
// 画图和两路鼠标回调共用这份布局。
typedef struct {
    int x[2], y, side;
    float scale;
} pause_layout_t;

static pause_layout_t pause_layout(void) {
    pause_layout_t layout;
    float scale = screen_w / 800.0f;
    if (scale > screen_h / 350.0f) scale = screen_h / 350.0f; // 超宽屏也得给第一行留个位置。
    layout.scale = scale;
    layout.side = (int)(156.0938f * scale + 0.5f);
    layout.y = (int)(screen_h * 0.5f + (62.4375f - 78.0469f) * scale + 0.5f);
    layout.x[0] = (int)(screen_w * 0.5f + (-158.0f - 78.0469f) * scale + 0.5f);
    layout.x[1] = (int)(screen_w * 0.5f + (171.7031f - 78.0469f) * scale + 0.5f);
    return layout;
}

static int pause_hit(pause_layout_t layout) {
    mouse_pos_t get = ENGINE(mouse_pos_t, E_MOUSE_POSITION);
    int x, y, i;
    if (!get) return QUIT_NONE;
    get(&x, &y);
    if (y >= layout.y && y < layout.y + layout.side)
        for (i = 0; i < 2; i++)
            if (x >= layout.x[i] && x < layout.x[i] + layout.side) return i;
    return QUIT_NONE;
}

static void pause_answer(int choice) {
    if (!pause_active || pause_answered || choice == QUIT_NONE) return;
    pause_answered = 1;
    clientcmd(choice == QUIT_YES ? "baldi_menu\n" : "baldi_resume\n");
}

static void pause_mouse(int down) {
    int hit;
    if (!!(mouse_buttons & 1) == !!down) return;
    refresh_screen();
    hit = pause_hit(pause_layout());
    if (down) {
        mouse_buttons |= 1;
        pause_pressed = hit;
        return;
    }
    mouse_buttons &= ~1;
    if (hit == pause_pressed) pause_answer(hit);
    pause_pressed = QUIT_NONE;
}

static void pause_line(const char *text, float baseline, float scale) {
    float unit = 36.0f * scale / BALDI_FONT_SIZE;
    float x = (screen_w - word_width(text, 36) * scale) * 0.5f - BALDI_FONT_LEFT * unit;
    int y = (int)(screen_h * 0.5f + baseline * scale - BALDI_FONT_BASELINE * unit + 0.5f);
    spr_set_t set = ENGINE(spr_set_t, E_SPR_SET);
    spr_draw_generic_t glyph = ENGINE(spr_draw_generic_t, E_SPR_GENERIC);
    if (!sprites[FONT_COMIC] || !set || !glyph) {
        words_size((int)x, y, text, 0, 0, 0, 29);
        return;
    }
    sprite_mode(2);
    set(sprites[FONT_COMIC], 0, 0, 0);
    for (; *text; text++) {
        int idx = *text - BALDI_FONT_FIRST;
        glyph(idx, (int)(x + 0.5f), y, NULL, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
              (int)(BALDI_FONT_WIDTH * unit + 0.5f), (int)(BALDI_FONT_HEIGHT * unit + 0.5f));
        x += baldi_font_advance[idx] * unit;
    }
    sprite_mode(0);
}

static void draw_pause(void) {
    pause_layout_t layout = pause_layout();
    DWORD now = GetTickCount();
    int i, hit = pause_hit(layout);
    if (hit != pause_hover) {
        pause_hover = hit;
        pause_hover_start = now;
    }
    pause_line("GAME PAUSE", -136.0f, layout.scale);
    pause_line("ARE YOU SURE YOU WANT TO QUIT?", -86.5f, layout.scale);
    pause_line("YES                         NO", -37.0f, layout.scale);
    for (i = 0; i < 2; i++) {
        // 原版这两段 Animator 动画用真实时间循环。游戏暂停了，按钮还得动。
        int frame = i == hit ? (int)(((now - pause_hover_start) % 800u) * 60u / 1000u) : 0;
        blit(sprites[i == QUIT_YES ? PAUSE_YES : PAUSE_NO], frame, layout.x[i], layout.y, layout.side,
             layout.side);
    }
    if (!(logged_draw & 16)) {
        log_event("draw first P branch");
        logged_draw |= 16;
    }
}

EXPORT int __cdecl Initialize(void *functions, int version) {
    typedef int(__cdecl * fn_t)(void *, int);
    fn_t fn = (fn_t)resolve("Initialize");
    engine = (void **)functions;
    log_event(fn ? "Initialize forwarding" : "Initialize missing original");
    {
        int result = fn ? fn(functions, version) : 0;
        log_event(result ? "Initialize returned success" : "Initialize returned failure");
        return result;
    }
}

EXPORT void __cdecl HUD_Init(void) {
    typedef void(__cdecl * fn_t)(void);
    fn_t fn = (fn_t)resolve("HUD_Init");
    log_event("HUD_Init entering original");
    if (fn) fn();
    set_pause(0);
    set_math_mouse(0);
    {
        hook_t hook = ENGINE(hook_t, E_HOOK);
        if (hook) hook("BaldiUI", on_baldi_ui);
    }
    log_event("HUD_Init BaldiUI hooked");
}

EXPORT int __cdecl HUD_VidInit(void) {
    typedef int(__cdecl * fn_t)(void);
    fn_t fn = (fn_t)resolve("HUD_VidInit");
    spr_load_t load = ENGINE(spr_load_t, E_SPR_LOAD);
    int result = fn ? fn() : 1, i, loaded = 0;
    char path[100], line[100];
    refresh_screen();
    native_buy = pause_keys = 0;
    loading_hud = !pause_active;
    loading_tick = GetTickCount();
    if (load) {
        capture_sprite = load("sprites/baldi_original/baldi.spr");
        if (!capture_sprite) log_event("capture sprite unavailable");
        for (i = 0; i < SPR_COUNT; i++) {
            snprintf(path, sizeof(path), "sprites/baldi_original/ui/%s.spr", sprite_names[i]);
            sprites[i] = load(path);
            if (sprites[i]) ++loaded;
        }
        for (i = 1; i <= 10; i++) {
            snprintf(path, sizeof(path), "sprites/baldi_original/ui/hud_item%d.spr", i);
            item_sprites[i] = load(path);
        }
    }
    snprintf(line, sizeof(line), "HUD_VidInit forwarded sprites=%d/%d screen=%dx%d", loaded, SPR_COUNT,
             screen_w, screen_h);
    log_event(line);
    return result;
}

static void loading_sprite(int frame, int x, int y, int w, int h) {
    blit(sprites[LOAD_SPIN], frame, x, y, w, h);
}

static void loading_glyph(int glyph, int x, int y, int w, int h) {
    spr_set_t set = ENGINE(spr_set_t, E_SPR_SET);
    spr_draw_generic_t draw = ENGINE(spr_draw_generic_t, E_SPR_GENERIC);
    if (!sprites[FONT_COMIC] || !set || !draw) return;
    sprite_mode(2);
    set(sprites[FONT_COMIC], 0, 0, 0);
    draw(glyph, x, y, NULL, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, w, h);
    sprite_mode(0);
}

EXPORT int __cdecl HUD_Redraw(float time, int intermission) {
    typedef int(__cdecl * fn_t)(float, int);
    fn_t fn = (fn_t)resolve("HUD_Redraw");
    // 暂停确认框是透的，先收起 CS 的瞄准镜和动态准星。
    int result = fn && !pause_active ? fn(time, intermission) : 1;
    if (!engine) return result;
    refresh_screen();
    if (loading_hud) {
        DWORD elapsed = GetTickCount() - loading_tick;
        if (elapsed < 8000 && sprites[LOAD_SPIN]) {
            unsigned bit = loading_hud == 2 ? 8192 : 16384;
            solid(0, 0, screen_w, screen_h, 255, 255, 255, 255);
            loading_layout(screen_w, screen_h, elapsed, loading_sprite, loading_glyph);
            if (!(logged_draw & bit)) {
                log_event(loading_hud == 2 ? "draw LOAD changelevel" : "draw LOAD waiting for spawn");
                logged_draw |= bit;
            }
            return result;
        }
        loading_hud = 0;
    }
    if (hidden_scene) {
        unsigned bit = hidden_scene == 1 ? 2048 : 4096;
        if (!(logged_draw & bit)) {
            log_event(hidden_scene == 1 ? "draw Secret scene" : "draw TestRoom scene");
            logged_draw |= bit;
        }
        return result;
    }
    if (state == 1 && !math_active && !pause_active)
        update_secondary();
    else
        cancel_secondary();
    // 服务端发 HideWeapon 掩码 24，关掉 CS 雷达、血量和计时器。
    // 钱、弹药、准星还用 CS 原来的。
    if (state == 2 && capture_phase == CAPTURE_FACE) {
        draw_capture(GetTickCount() - capture_started);
        return result;
    }
    if (state == 2 && capture_phase == CAPTURE_DEATH) {
        if (fn && !(logged_draw & 64)) {
            log_event("draw L2 native death");
            logged_draw |= 64;
        }
        return result; // 前面已经调过 CS 的 HUD_Redraw，死亡画面别再盖一层。
    }
    if (state == 2 || state == 3) {
        draw_end();
        return result;
    }
    if (state == 1 || state == 4) {
        draw_hud();
        if (math_active) draw_math();
        if (pause_active) draw_pause();
        if (math_active || pause_active) draw_cursor();
    }
    if (rope && !(logged_draw & 4)) {
        log_event("draw first J branch");
        logged_draw |= 4;
    }
    return result;
}

static void request_menu(void) {
    if (!menu_requested) {
        menu_requested = 1;
        clientcmd("baldi_menu\n");
    }
}

EXPORT int __cdecl HUD_Key_Event(int down, int key, const char *binding) {
    typedef int(__cdecl * fn_t)(int, int, const char *);
    fn_t fn = (fn_t)resolve("HUD_Key_Event");
    int pause_bit = key == K_ESCAPE ? 1 : key == K_PAUSE ? 2 : key == 'p' ? 4 : 0;
    if (pause_bit & pause_keys) {
        if (!down) pause_keys &= ~pause_bit;
        return 0;
    }
    // 按下左键时本子还开着，松开时可能已经合上，只剩键盘回调报松手。
    if (!math_active && !pause_active && key == K_MOUSE1 && !down) mouse_buttons &= ~1;
    if (hidden_scene) {
        if (down && key == K_ESCAPE) {
            request_menu();
            return 0;
        }
        return fn ? fn(down, key, binding) : 1;
    }
    if (state == 3) return 0;
    if (capture_phase && down) return 0;
    if (native_buy) {
        if (key == K_ESCAPE && down) {
            // 不接 Esc，Xash 就会弹主菜单。走 CS 的 slot10，让客户端和服务端一起关购买栏。
            pause_keys |= pause_bit;
            clientcmd("slot10\n");
            return 0;
        }
        return fn ? fn(down, key, binding) : 1;
    }
    if (state == 1 && !math_active && !pause_active && key == K_MOUSE2) {
        secondary_key(down);
        return 0;
    }
    if (math_active) {
        if (key == K_MOUSE1) {
            math_mouse(down);
            return 0;
        }
        if (down) {
            if (key >= '0' && key <= '9') {
                answer_char((char)key);
                return 0;
            }
            if (key == '-' || key == K_KP_MINUS) {
                answer_char('-');
                return 0;
            }
            if (key == K_BACKSPACE || key == K_BACKSPACE_GOLDSRC) {
                if (answer_len) answer[--answer_len] = 0;
                return 0;
            }
            if (key == K_ENTER || key == K_KP_ENTER) {
                answer_send();
                return 0;
            }
        }
        // 原版答题时不能暂停。巴迪监考，Esc 也救不了你。
        return 0;
    }
    if (down && pause_bit && (state == 1 || pause_active)) {
        pause_keys |= pause_bit;
        if (pause_active)
            pause_answer(QUIT_NO);
        else
            clientcmd("baldi_pause\n");
        return 0;
    }
    if (pause_active) {
        if (key == K_MOUSE1) pause_mouse(down);
        if (down && key == 'n') pause_answer(QUIT_NO);
        if (down && key == 'y') pause_answer(QUIT_YES);
        return 0;
    }
    if (down && state == 2) {
        if (key == 'y') {
            clientcmd(mode ? "setinfo baldi_mode endless\nmap baldi_original\n"
                           : "setinfo baldi_mode story\nmap baldi_original\n");
            return 0;
        }
        if (key == 'n') {
            clientcmd("baldi_menu\n");
            return 0;
        }
    }
    return fn ? fn(down, key, binding) : 1;
}

EXPORT void __cdecl IN_MouseEvent(int buttons) {
    typedef void(__cdecl * fn_t)(int);
    fn_t fn = (fn_t)resolve("IN_MouseEvent");
    if (hidden_scene) {
        if (fn) fn(buttons);
        mouse_buttons = buttons;
        return;
    }
    if (state == 3) {
        mouse_buttons = buttons;
        if (fn) fn(0);
        return;
    }
    // Xash 先报鼠标位，CS 客户端稍后才合成 Key_Event。
    // 先认出右键按下和松开，再屏蔽原生 attack2，否则用瓶汽水也会开镜。
    if (state == 1 && !native_buy && !math_active && !pause_active && ((buttons ^ mouse_buttons) & 2))
        secondary_key((buttons & 2) != 0);
    if (pause_active)
        pause_mouse(buttons & 1);
    else if (math_active)
        math_mouse(buttons & 1);
    mouse_buttons = buttons;
    if (!math_active && !pause_active && fn)
        fn(capture_phase ? 0 : (state == 1 && !native_buy ? buttons & ~2 : buttons));
}

EXPORT void __cdecl HUD_Reset(void) {
    typedef void(__cdecl * fn_t)(void);
    fn_t fn = (fn_t)resolve("HUD_Reset");
    if (fn) fn();
    results_pending = results_drawn = 0;
    native_buy = pause_keys = 0;
    cancel_secondary();
    set_pause(0);
    set_math_mouse(0);
    mouse_buttons = 0;
    flip_view = hidden_scene = cheat_text = menu_requested = 0;
    last_mode = -1;
    capture_phase = CAPTURE_NONE;
    state = 0;
    math_active = 0;
    pause_active = 0;
    face_talk_until = 0;
    answer_len = 0;
    answer[0] = 0;
}

EXPORT void __cdecl HUD_Shutdown(void) {
    typedef void(__cdecl * fn_t)(void);
    fn_t fn = (fn_t)resolve("HUD_Shutdown");
    if (fn) fn();
    results_pending = results_drawn = 0;
    native_buy = pause_keys = 0;
    set_pause(0);
    set_math_mouse(0);
    flip_view = hidden_scene = cheat_text = menu_requested = 0;
    last_mode = -1;
    capture_phase = CAPTURE_NONE;
    state = 0;
    math_active = 0;
    pause_active = 0;
}

// 只用 Xash 的 common/q_client.h 和 common/ref_params.h 里开头这几项。
// 翻转留在镜头里，别把 roll 传给服务端。右轴翻了就反转横移，前进方向照旧。
typedef struct {
    int16_t lerp;
    uint8_t msec, pad;
    float angles[3], forward, side;
} move_prefix_t;

typedef struct {
    float origin[3], angles[3], forward[3], right[3], up[3];
} ref_prefix_t;

static int flipped_camera(void) {
    return flip_view && !hidden_scene && (state == 1 || state == 4);
}

EXPORT void __cdecl V_CalcRefdef(ref_prefix_t *view) {
    typedef void(__cdecl * fn_t)(ref_prefix_t *);
    fn_t fn = (fn_t)resolve("V_CalcRefdef");
    int i;
    if (fn) fn(view);
    if (!view || !flipped_camera()) return;
    view->angles[2] += 180.0f;
    for (i = 0; i < 3; i++) {
        view->right[i] = -view->right[i];
        view->up[i] = -view->up[i];
    }
    if (!(logged_draw & 1024)) {
        log_event("draw Fliparoo camera");
        logged_draw |= 1024;
    }
}

EXPORT void __cdecl CL_CreateMove(float dt, move_prefix_t *move, int active) {
    typedef void(__cdecl * fn_t)(float, move_prefix_t *, int);
    fn_t fn = (fn_t)resolve("CL_CreateMove");
    if (fn) fn(dt, move, active);
    if (active && move && flipped_camera()) move->side = -move->side;
}

EXPORT void __cdecl IN_ClientLookEvent(float yaw, float pitch) {
    typedef void(__cdecl * fn_t)(float, float);
    fn_t fn = (fn_t)resolve("IN_ClientLookEvent");
    // 原版 Fliparoo 反转鼠标 X 轴。CS 还能抬头低头，所以 Y 轴也要翻。
    if (flipped_camera()) {
        yaw = -yaw;
        pitch = -pitch;
    }
    if (fn) fn(yaw, pitch);
}

// Xash 先调 CS16Client 的 F（secured client API），再查单独导出的函数。
// F 要是也直接转发，整套界面回调就被绕过去了。先拿原表，再只换我们接管的几个位置，
// 让 CS 继续负责移动和预测。
EXPORT void __cdecl F(void *api) {
    typedef void(__cdecl * fn_t)(void *);
    fn_t original_f = (fn_t)resolve("F");
    void **table = (void **)api;
    if (!original_f) {
        if (table) memset(table, 0, 40 * sizeof(void *));
        log_event("F original unavailable");
        return;
    }
    if (original_f) original_f(api);
    if (!table) return;
    table[0] = (void *)Initialize;
    table[1] = (void *)HUD_Init;
    table[2] = (void *)HUD_VidInit;
    table[3] = (void *)HUD_Redraw;
    table[5] = (void *)HUD_Reset;
    table[11] = (void *)IN_MouseEvent;
    table[14] = (void *)CL_CreateMove;
    table[19] = (void *)V_CalcRefdef;
    table[26] = (void *)HUD_Shutdown;
    table[34] = (void *)HUD_Key_Event;
    log_event(original_f ? "F installed proxy callbacks" : "F missing original callback table");
}

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) self_module = module;
    return TRUE;
}
