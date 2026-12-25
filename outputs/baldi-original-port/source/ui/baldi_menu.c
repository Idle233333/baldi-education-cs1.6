/* Xash3D / GoldSrc 的 32 位 menu.dll。
 * 贴图提取自玩家本地的 Baldi's Basics Classic 1.4.3。
 * 引擎 ABI 参照 FWGS cs16-client 的 engine/menu_int.h（GPL-3.0-or-later）。 */

#include <windows.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "upstream/cs16-client-main/engine/menu_int.h"
#include "../original-fonts/comic-metrics.h"
#include "loading.h"

#define K_ENTER 13
#define K_ESCAPE 27
#define K_UPARROW 128
#define K_DOWNARROW 129
#define K_MOUSE1 241
#define KEY_GAME 1
#define KEY_MENU 2

typedef enum { PAGE_HOME, PAGE_MODE, PAGE_HOW, PAGE_OPTIONS, PAGE_CREDITS } page_t;

typedef enum {
    IMG_TITLE,
    IMG_START,
    IMG_START_ON,
    IMG_STORY,
    IMG_STORY_ON,
    IMG_ENDLESS,
    IMG_ENDLESS_ON,
    IMG_HOW,
    IMG_HOW_ON,
    IMG_OPTIONS,
    IMG_OPTIONS_ON,
    IMG_CREDITS,
    IMG_CREDITS_ON,
    IMG_EXIT,
    IMG_EXIT_ON,
    IMG_BACK,
    IMG_BACK_ON,
    IMG_CURSOR,
    IMG_FONT,
    IMG_MODE_BACK,
    IMG_MODE_BACK_ON,
    IMG_WARNING,
    IMG_COUNT
} image_id;

static const char *const image_paths[IMG_COUNT] = {"gfx/baldi_original/ui/title.png",
                                                   "gfx/baldi_original/ui/start.png",
                                                   "gfx/baldi_original/ui/start_selected.png",
                                                   "gfx/baldi_original/ui/story.png",
                                                   "gfx/baldi_original/ui/story_selected.png",
                                                   "gfx/baldi_original/ui/endless.png",
                                                   "gfx/baldi_original/ui/endless_selected.png",
                                                   "gfx/baldi_original/ui/how.png",
                                                   "gfx/baldi_original/ui/how_selected.png",
                                                   "gfx/baldi_original/ui/options.png",
                                                   "gfx/baldi_original/ui/options_selected.png",
                                                   "gfx/baldi_original/ui/credits.png",
                                                   "gfx/baldi_original/ui/credits_selected.png",
                                                   "gfx/baldi_original/ui/exit.png",
                                                   "gfx/baldi_original/ui/exit_selected.png",
                                                   "gfx/baldi_original/ui/back.png",
                                                   "gfx/baldi_original/ui/back_selected.png",
                                                   "gfx/baldi_original/ui/cursor.png",
                                                   "gfx/baldi_original/ui/font_comic.png",
                                                   "gfx/baldi_original/ui/mode_back.png",
                                                   "gfx/baldi_original/ui/mode_back_selected.png",
                                                   "gfx/baldi_original/ui/warning.png"};

// CS16Client 还得经由 MenuFactory 取字体和本地化服务，原菜单 DLL 要留着。
static HMODULE native_menu;
static UI_FUNCTIONS native_ui;
static int native_ready;

static void *native_export(const char *name) {
    if (!native_menu) {
        char file[MAX_PATH];
        HMODULE self = NULL;
        char *slash;
        MEMORY_BASIC_INFORMATION region;
        if (VirtualQuery((LPCVOID)&native_export, &region, sizeof(region)))
            self = (HMODULE)region.AllocationBase;
        if (!self || !GetModuleFileNameA(self, file, sizeof(file))) return NULL;
        slash = strrchr(file, '\\');
        if (!slash) return NULL;
        strcpy(slash + 1, "menu_cs16.dll");
        native_menu = LoadLibraryA(file);
        if (!native_menu) {
            strcpy(slash + 1, "cl_dlls\\menu_cs16.dll");
            native_menu = LoadLibraryA(file);
        }
    }
    return native_menu ? (void *)GetProcAddress(native_menu, name) : NULL;
}

__declspec(dllexport) void *CreateInterface(const char *name, int *result) {
    typedef void *(__cdecl * factory_t)(const char *, int *);
    factory_t factory = (factory_t)native_export("CreateInterface");
    if (!factory) {
        if (result) *result = 1;
        return NULL;
    }
    return factory(name, result);
}

__declspec(dllexport) int GetExtAPI(int version, void *out, void *in) {
    typedef int(__cdecl * ext_t)(int, void *, void *);
    ext_t get = (ext_t)native_export("GetExtAPI");
    unsigned char callbacks[1024] = {0};
    (void)out;
    if (get) get(version, callbacks, in);
    return 0;
}

static HIMAGE pictures[IMG_COUNT], spin[SPIN_IMAGES];
static int warning_pending = 1, warning_shown, menu_audio, load_kind, queued, loading_drawn;
static DWORD load_start, title_since;
static int test_story;

static void spin_path(char *path, int i) {
    sprintf(path, "gfx/baldi_original/ui/spin%04d.png", i);
}

static ui_enginefuncs_t *eng;
static ui_globalvars_t *globals;
static page_t page = PAGE_HOME;
static int visible, mouse_x, mouse_y, hovered = -1, selected;
static float volume = .7f, sensitivity = 3.0f;
static int init_logged;

static void log_event(const char *message) {
    FILE *f = fopen("baldi-ui.log", "a");
    if (f) {
        fprintf(f, "menu: %s\n", message);
        fclose(f);
    }
}

typedef struct {
    int x, y, w, h;
    image_id normal, active;
    int action;
} button_t;

enum { ACT_MODE, ACT_HOW, ACT_OPTIONS, ACT_CREDITS, ACT_EXIT, ACT_STORY, ACT_ENDLESS, ACT_BACK };

static button_t buttons[8];
static int button_count;
static float scale, left, top;

// 菜单按 640 × 480 排版，留白两边平分。鼠标命中时把这套变换倒过来算。
static void layout(void) {
    int width = globals && globals->scrWidth > 0 ? globals->scrWidth : 640;
    int height = globals && globals->scrHeight > 0 ? globals->scrHeight : 480;
    float sx = width / 640.0f, sy = height / 480.0f;
    scale = sx < sy ? sx : sy;
    left = (width - 640.0f * scale) / 2;
    top = (height - 480.0f * scale) / 2;
}

static int px(int x) {
    return (int)(left + x * scale + .5f);
}

static int py(int y) {
    return (int)(top + y * scale + .5f);
}

static int ps(int n) {
    return (int)(n * scale + .5f);
}

static void picture(image_id id, int x, int y, int w, int h, int transparent) {
    if (!eng || !pictures[id]) return;
    eng->pfnPIC_Set(pictures[id], 255, 255, 255, 255);
    if (transparent)
        eng->pfnPIC_DrawTrans(px(x), py(y), ps(w), ps(h), NULL);
    else
        eng->pfnPIC_Draw(px(x), py(y), ps(w), ps(h), NULL);
}

static wrect_t glyph_rect(int index) {
    // 字库每行排 16 个字，wrect_t 的顺序是左、右、上、下。
    int left_px = (index % 16) * BALDI_FONT_WIDTH;
    int top_px = (index / 16) * BALDI_FONT_HEIGHT;
    return (wrect_t){left_px, left_px + BALDI_FONT_WIDTH, top_px, top_px + BALDI_FONT_HEIGHT};
}

static void print(int x, int y, const char *str) {
    float pen = x;
    const unsigned char *s = (const unsigned char *)str;
    if (eng && pictures[IMG_FONT]) {
        for (; *s; s++)
            if (*s >= BALDI_FONT_FIRST && *s <= BALDI_FONT_LAST) {
                int index = *s - BALDI_FONT_FIRST;
                wrect_t rc = glyph_rect(index);
                eng->pfnPIC_Set(pictures[IMG_FONT], 10, 10, 10, 255);
                eng->pfnPIC_DrawTrans(px((int)(pen - BALDI_FONT_LEFT * .64f)), py(y), ps(20), ps(26), &rc);
                pen += baldi_font_advance[index] * .64f;
            }
    } else if (eng && eng->pfnDrawSetTextColor && eng->pfnDrawConsoleString) {
        eng->pfnDrawSetTextColor(10, 10, 10, 255);
        eng->pfnDrawConsoleString(px(x), py(y), str);
    }
}

// PlayMenu 用 TextMesh Pro 排字。先按单词换行，再把整段放到框中央。
static float text_width(const char *s, float point) {
    float width = 0;
    for (; *s; s++)
        if ((unsigned char)*s >= BALDI_FONT_FIRST && (unsigned char)*s <= BALDI_FONT_LAST)
            width += baldi_font_advance[(unsigned char)*s - BALDI_FONT_FIRST] * point / 24.0f;
    return width;
}

static void print_sized(float x, float y, float point, const char *s) {
    float pen = x, font_scale = point / 24.0f;
    for (; *s; s++)
        if ((unsigned char)*s >= BALDI_FONT_FIRST && (unsigned char)*s <= BALDI_FONT_LAST) {
            int index = (unsigned char)*s - BALDI_FONT_FIRST;
            wrect_t rc = glyph_rect(index);
            eng->pfnPIC_Set(pictures[IMG_FONT], 0, 0, 0, 255);
            eng->pfnPIC_DrawTrans(px((int)(pen - BALDI_FONT_LEFT * font_scale)), py((int)y),
                                  ps((int)(BALDI_FONT_WIDTH * font_scale + .5f)),
                                  ps((int)(BALDI_FONT_HEIGHT * font_scale + .5f)), &rc);
            pen += baldi_font_advance[index] * font_scale;
        }
}

static void print_box(int x, int y, int w, int h, float point, const char *text) {
    char lines[12][128] = {{0}}, word[128];
    int line_count = 1, word_len = 0;
    const char *cursor = text;
    while (*cursor && line_count <= 12) {
        if (*cursor == '\n') {
            if (line_count < 12) line_count++;
            cursor++;
            continue;
        }
        if (*cursor == ' ') {
            cursor++;
            continue;
        }
        word_len = 0;
        while (*cursor && *cursor != ' ' && *cursor != '\n' && word_len < 127)
            word[word_len++] = *cursor++;
        word[word_len] = 0;
        char candidate[256];
        snprintf(candidate, sizeof(candidate), "%s%s%s", lines[line_count - 1],
                 lines[line_count - 1][0] ? " " : "", word);
        if (lines[line_count - 1][0] && text_width(candidate, point) > w && line_count < 12) line_count++;
        if (lines[line_count - 1][0]) strcat(lines[line_count - 1], " ");
        strncat(lines[line_count - 1], word, 127 - strlen(lines[line_count - 1]));
    }
    float line_height = 33.0f * point / 24.0f;
    float first = y + (h - line_count * line_height) * .5f;
    int i;
    for (i = 0; i < line_count; i++)
        print_sized(x + (w - text_width(lines[i], point)) * .5f, first + i * line_height, point, lines[i]);
}

static void add_button(int x, int y, int w, int h, image_id image, image_id selected_image, int action) {
    if (button_count >= 8) return;
    buttons[button_count++] = (button_t){x, y, w, h, image, selected_image, action};
}

static void setup_buttons(void) {
    button_count = 0;
    switch (page) {
        case PAGE_HOME:
            add_button(456, 350, 106, 35, IMG_START, IMG_START_ON, ACT_MODE);
            add_button(406, 392, 218, 35, IMG_HOW, IMG_HOW_ON, ACT_HOW);
            add_button(485, 424, 149, 35, IMG_OPTIONS, IMG_OPTIONS_ON, ACT_OPTIONS);
            add_button(8, 425, 139, 35, IMG_CREDITS, IMG_CREDITS_ON, ACT_CREDITS);
            add_button(575, 8, 59, 65, IMG_EXIT, IMG_EXIT_ON, ACT_EXIT);
            break;
        case PAGE_MODE:
            add_button(0, 0, 864, 216, IMG_STORY, IMG_STORY_ON, ACT_STORY);
            add_button(-224, 264, 864, 216, IMG_ENDLESS, IMG_ENDLESS_ON, ACT_ENDLESS);
            add_button(-54, 437, 216, 43, IMG_MODE_BACK, IMG_MODE_BACK_ON, ACT_BACK);
            break;
        case PAGE_HOW:
        case PAGE_OPTIONS:
        case PAGE_CREDITS:
            add_button(552, 430, 81, 35, IMG_BACK, IMG_BACK_ON, ACT_BACK);
            break;
    }
}

static int hit_test(void) {
    int x = (int)((mouse_x - left) / scale);
    int y = (int)((mouse_y - top) / scale);
    int i;
    for (i = button_count - 1; i >= 0; --i) {
        const button_t *b = &buttons[i];
        if (x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h) return i;
    }
    return -1;
}

static void action(int action_id) {
    if (!eng) return;
    switch (action_id) {
        case ACT_MODE:
            page = PAGE_MODE;
            break;
        case ACT_HOW:
            page = PAGE_HOW;
            break;
        case ACT_OPTIONS:
            page = PAGE_OPTIONS;
            break;
        case ACT_CREDITS:
            page = PAGE_CREDITS;
            break;
        case ACT_EXIT:
            eng->pfnClientCmd(1, "quit\n");
            return;
        case ACT_STORY:
        case ACT_ENDLESS:
            if (load_kind) return;
            if (eng->pfnFileExists && !eng->pfnFileExists("maps/baldi_original.bsp", 1)) {
                log_event("missing maps/baldi_original.bsp");
                return;
            }
            warning_pending = menu_audio = 0;
            load_kind = action_id == ACT_ENDLESS ? 2 : 1;
            queued = loading_drawn = 0;
            eng->pfnClientCmd(1, "stopsound\n");
            return;
        case ACT_BACK:
            page = PAGE_HOME;
            break;
    }
    selected = 0;
    setup_buttons();
}

static int UI_VidInit(void) {
    int i, loaded = 0;
    if (native_ready && native_ui.pfnVidInit) native_ui.pfnVidInit();
    for (i = 0; i < IMG_COUNT; ++i)
        pictures[i] = eng->pfnPIC_Load(image_paths[i], NULL, 0, PIC_NEAREST);
    for (i = 0; i < IMG_COUNT; ++i)
        if (pictures[i]) ++loaded;
    for (i = 0; i < SPIN_IMAGES; i++) {
        char path[96];
        spin_path(path, i);
        spin[i] = eng->pfnPIC_Load(path, NULL, 0, PIC_NEAREST);
        if (spin[i]) ++loaded;
    }
    if (!init_logged) {
        char line[100];
        sprintf(line, "UI_VidInit title=%d textures=%d/%d screen=%dx%d", pictures[IMG_TITLE] != 0, loaded,
                IMG_COUNT + SPIN_IMAGES, globals->scrWidth, globals->scrHeight);
        log_event(line);
        init_logged = 1;
    }
    layout();
    setup_buttons();
    return 1;
}

static void start_story(void) {
    test_story = 1;
}

static void UI_Init(void) {
    if (native_ready && native_ui.pfnInit) native_ui.pfnInit();
    if (eng->pfnAddCommand) eng->pfnAddCommand("baldi_start_story", start_story);
    UI_VidInit();
}

static void UI_Shutdown(void) {
    int i;
    if (native_ready && native_ui.pfnShutdown) native_ui.pfnShutdown();
    for (i = 0; i < IMG_COUNT; ++i)
        if (pictures[i]) eng->pfnPIC_Free(image_paths[i]);
    for (i = 0; i < SPIN_IMAGES; i++)
        if (spin[i]) {
            char path[96];
            spin_path(path, i);
            eng->pfnPIC_Free(path);
        }
}

static void title_audio(void) {
    if (menu_audio || !eng->pfnPlayLocalSound) return;
    menu_audio = 1;
    eng->pfnPlayLocalSound("baldi_original/npc/bal_mainmenu.wav");
    eng->pfnPlayLocalSound("baldi_original/npc/mus_intro.wav");
    log_event("original main menu audio started");
}

static void load_png(int frame, int x, int y, int w, int h) {
    if (!spin[frame]) return;
    eng->pfnPIC_Set(spin[frame], 255, 255, 255, 255);
    eng->pfnPIC_DrawTrans(x, y, w, h, NULL);
}

static void load_letter(int index, int x, int y, int w, int h) {
    wrect_t r = glyph_rect(index);
    if (!pictures[IMG_FONT]) return;
    eng->pfnPIC_Set(pictures[IMG_FONT], 0, 0, 0, 255);
    eng->pfnPIC_DrawTrans(x, y, w, h, &r);
}

static void loading_page(DWORD elapsed) {
    eng->pfnFillRGBA(0, 0, globals->scrWidth, globals->scrHeight, 255, 255, 255, 255);
    loading_layout(globals->scrWidth, globals->scrHeight, elapsed, load_png, load_letter);
}

static void UI_Redraw(float time) {
    int i;
    (void)time;
    if (!eng || globals->scrWidth <= 0 || globals->scrHeight <= 0) return;
    int playing = eng->pfnClientInGame && eng->pfnClientInGame();
    if (playing) load_kind = queued = loading_drawn = 0;
    if (!playing && (load_kind || !visible)) {
        DWORD tick = GetTickCount();
        if (!loading_drawn) {
            load_start = tick;
            loading_drawn = 1;
            log_event(load_kind == 1   ? "draw LOAD story"
                      : load_kind == 2 ? "draw LOAD endless"
                                       : "draw LOAD connection");
        }
        loading_page(tick - load_start);
        // 本地 map 命令一执行，渲染就停。先等巴迪转到正脸，再把命令排到下一帧，只发一次。
        if (load_kind && !queued && tick - load_start >= 500) {
            queued = 1;
            eng->pfnClientCmd(0, load_kind == 2 ? "setinfo baldi_mode endless\nmap baldi_original\n"
                                                : "setinfo baldi_mode story\nmap baldi_original\n");
            log_event("LOAD map queued");
        }
        return;
    }
    if (!visible) return;
    layout();
    if (warning_pending && !playing && pictures[IMG_WARNING]) {
        eng->pfnFillRGBA(0, 0, globals->scrWidth, globals->scrHeight, 0, 0, 0, 255);
        picture(IMG_WARNING, 0, 0, 640, 480, 1);
        if (!warning_shown) {
            warning_shown = 1;
            log_event("draw startup WarningScreen");
        }
        if (test_story) {
            test_story = 0;
            action(ACT_STORY);
        }
        return;
    }
    if (test_story && !playing) {
        test_story = 0;
        action(ACT_STORY);
        return;
    }
    // changelevel 途中偶尔会闪过一次 SetActiveMenu(1)。
    // 等首页稳住 200 毫秒再打招呼，免得进了密室还听见老师在门口迎宾。
    if (page == PAGE_HOME && !playing && !menu_audio) {
        if (!title_since) title_since = GetTickCount();
        if (GetTickCount() - title_since >= 200) title_audio();
    }
    setup_buttons();
    hovered = hit_test();
    eng->pfnFillRGBA(0, 0, globals->scrWidth, globals->scrHeight, 255, 255, 255, 255);
    if (page != PAGE_MODE) picture(IMG_TITLE, 0, 0, 640, 480, 0);
    if (page != PAGE_HOME) {
        eng->pfnFillRGBA(px(0), py(0), ps(640), ps(480), 255, 255, 255, page == PAGE_MODE ? 255 : 246);
        if (page == PAGE_MODE) {
            int selected_mode = hovered >= 0 ? hovered : selected;
            picture(selected_mode == 0 ? IMG_STORY_ON : IMG_STORY, 0, 0, 864, 216, 1);
            picture(selected_mode == 1 ? IMG_ENDLESS_ON : IMG_ENDLESS, -224, 264, 864, 216, 1);
            print_box(220, -30, 385, 258, 27.0f,
                      "Story Mode:\nCollect all 7 notebooks, and then exit the school, to win!");
            print_box(-1, 281, 385, 169, 30.37f, "Endless Mode:\nCollect as many notebooks as you can!");
        } else if (page == PAGE_HOW) {
            picture(IMG_HOW, 195, 25, 217, 28, 1);
            print(42, 95, "Collect notebooks. Solve Baldi's math questions.");
            print(42, 125, "Avoid Baldi and the school characters.");
            print(42, 155, "Find the exits after collecting all seven notebooks.");
            print(42, 205, "W A S D: move   Shift: run");
            print(42, 235, "Left click: interact with objects, otherwise fire");
            print(42, 265, "Right click: tap to use item, hold to aim");
            print(42, 295, "Wheel / Z X C: select item   R: reload");
        } else if (page == PAGE_OPTIONS) {
            picture(IMG_OPTIONS, 247, 25, 146, 27, 1);
            print(48, 110, "Mouse sensitivity");
            print(48, 145, "[   -   ]                 [   +   ]");
            print(48, 220, "Volume");
            print(48, 255, "[   -   ]                 [   +   ]");
            {
                char value[40];
                sprintf(value, "%.1f", sensitivity);
                print(195, 145, value);
                sprintf(value, "%d%%", (int)(volume * 100 + .5f));
                print(195, 255, value);
            }
        } else if (page == PAGE_CREDITS) {
            picture(IMG_CREDITS, 250, 25, 137, 27, 1);
            print(55, 110, "Baldi's Basics Classic by Basically Games.");
            print(55, 145, "This is a local GoldSrc compatibility project.");
        }
    }
    for (i = 0; i < button_count; ++i) {
        const button_t *b = &buttons[i];
        if (page == PAGE_MODE && i < 2) continue;
        picture((i == hovered || i == selected) ? b->active : b->normal, b->x, b->y, b->w, b->h, 1);
    }
    picture(IMG_CURSOR, (int)((mouse_x - left) / scale), (int)((mouse_y - top) / scale), 32, 32, 1);
}

static void adjust_option(void) {
    int x = (int)((mouse_x - left) / scale), y = (int)((mouse_y - top) / scale);
    if (x <= 45 || x >= 290) return;
    // 左半边是减号，右半边是加号。上排调灵敏度，下排调音量。
    float step = x < 165 ? -1.0f : 1.0f;
    if (y > 126 && y < 185) {
        sensitivity += step * .5f;
        if (sensitivity < .5f) sensitivity = .5f;
        if (sensitivity > 20) sensitivity = 20;
        eng->pfnCvarSetValue("sensitivity", sensitivity);
    }
    if (y > 236 && y < 295) {
        volume += step * .1f;
        if (volume < 0) volume = 0;
        if (volume > 1) volume = 1;
        eng->pfnCvarSetValue("volume", volume);
    }
}

static void UI_KeyEvent(int key, int down) {
    if (!visible || !down || load_kind) return;
    if (warning_pending) {
        warning_pending = 0;
        page = PAGE_HOME;
        selected = 0;
        setup_buttons();
        title_audio();
        return;
    }
    if (key == K_MOUSE1) {
        int hit = hit_test();
        if (hit >= 0)
            action(buttons[hit].action);
        else if (page == PAGE_OPTIONS)
            adjust_option();
        return;
    }
    if (key == K_ESCAPE) {
        if (page != PAGE_HOME) action(ACT_BACK);
        return;
    }
    if (key == K_UPARROW) {
        if (selected > 0) --selected;
        return;
    }
    if (key == K_DOWNARROW) {
        if (selected + 1 < button_count) ++selected;
        return;
    }
    if (key == K_ENTER && selected < button_count) action(buttons[selected].action);
}

static void UI_MouseMove(int x, int y) {
    mouse_x = x;
    mouse_y = y;
}

static void UI_SetActiveMenu(int active) {
    // 按 Esc 通常走 HUD_Key_Event。引擎自己叫出菜单时也走同一个暂停逻辑，
    // 按键还给游戏管，免得回去以后人站着不动。
    if (active && eng->pfnClientInGame && eng->pfnClientInGame()) {
        visible = warning_pending = menu_audio = load_kind = queued = loading_drawn = 0;
        title_since = 0;
        page = PAGE_HOME;
        selected = 0;
        hovered = -1;
        button_count = 0;
        eng->pfnSetKeyDest(KEY_GAME);
        eng->pfnClientCmd(1, "baldi_pause\n");
        return;
    }
    visible = active != 0;
    if (!visible) {
        warning_pending = 0;
        menu_audio = 0;
        title_since = 0;
    }
    if (visible && queued) {
        load_kind = queued = loading_drawn = 0;
    }
    if (visible) {
        page = PAGE_HOME;
        selected = 0;
        title_since = 0;
        eng->pfnSetKeyDest(KEY_MENU);
    } else
        eng->pfnSetKeyDest(KEY_GAME);
    setup_buttons();
}

static void UI_AddServerToList(struct netadr_s addr, const char *info) {
    (void)addr;
    (void)info;
}

static void UI_GetCursorPos(int *x, int *y) {
    if (x) *x = mouse_x;
    if (y) *y = mouse_y;
}

static void UI_SetCursorPos(int x, int y) {
    mouse_x = x;
    mouse_y = y;
}

static void UI_ShowCursor(int show) {
    (void)show;
}

static void UI_CharEvent(int key) {
    (void)key;
}

static int UI_MouseInRect(void) {
    return 1;
}

static int UI_IsVisible(void) {
    return visible;
}

static int UI_CreditsActive(void) {
    return 0;
}

static void UI_FinalCredits(void) {
    page = PAGE_CREDITS;
    UI_SetActiveMenu(1);
}

__declspec(dllexport) int GetMenuAPI(UI_FUNCTIONS *out, ui_enginefuncs_t *in, ui_globalvars_t *vars) {
    if (!out || !in || !vars) return 0;
    eng = in;
    globals = vars;
    {
        typedef int(__cdecl * api_t)(UI_FUNCTIONS *, ui_enginefuncs_t *, ui_globalvars_t *);
        api_t get = (api_t)native_export("GetMenuAPI");
        if (get) native_ready = get(&native_ui, in, vars);
    }
    log_event(native_ready ? "native CS menu services initialized" : "native CS menu services unavailable");
    log_event("GetMenuAPI attached");
    memset(out, 0, sizeof(*out));
    out->pfnVidInit = UI_VidInit;
    out->pfnInit = UI_Init;
    out->pfnShutdown = UI_Shutdown;
    out->pfnRedraw = UI_Redraw;
    out->pfnKeyEvent = UI_KeyEvent;
    out->pfnMouseMove = UI_MouseMove;
    out->pfnSetActiveMenu = UI_SetActiveMenu;
    out->pfnAddServerToList = UI_AddServerToList;
    out->pfnGetCursorPos = UI_GetCursorPos;
    out->pfnSetCursorPos = UI_SetCursorPos;
    out->pfnShowCursor = UI_ShowCursor;
    out->pfnCharEvent = UI_CharEvent;
    out->pfnMouseInRect = UI_MouseInRect;
    out->pfnIsVisible = UI_IsVisible;
    out->pfnCreditsActive = UI_CreditsActive;
    out->pfnFinalCredits = UI_FinalCredits;
    return 1;
}
