// 复用游戏绘制函数，把每条绘图指令写进文件，离屏预览不用碰桌面。
#include <windows.h>
#include <stdio.h>
#include <string.h>
#define log_event proxy_log_event
#define cvar_t proxy_cvar_t
#define baldi_font_advance proxy_font_advance
#include "baldi_client_proxy.c"
#undef log_event
#undef cvar_t
#undef baldi_font_advance
#include "baldi_menu.c"
static FILE *trace;
static char paths[256][200];
static int next_image = 1, current_image, tint[4] = {255, 255, 255, 255};
static void *capture_engine[160];
static int preview_x, preview_y;

static void preview_pointer(int *x, int *y) {
    *x = preview_x;
    *y = preview_y;
}

static void begin(const char *name) {
    fprintf(trace, "FRAME %s %d %d\n", name, screen_w, screen_h);
}

static void *load_sprite(const char *p) {
    int id = next_image++;
    snprintf(paths[id], 200, "%s", p);
    return (void *)id;
}

static void set_sprite(void *id, int r, int g, int b) {
    current_image = (int)id;
    tint[0] = r;
    tint[1] = g;
    tint[2] = b;
    tint[3] = 255;
}

static void draw_sprite(int frame, int x, int y, const rect_t *rc, int src_blend, int dst_blend, int w,
                        int h) {
    fprintf(trace, "SPR %s %d %d %d %d %d %d %d %d %d\n", paths[current_image], frame, x, y, w, h, tint[0],
            tint[1], tint[2], tint[3]);
}

static void capture_fill(int x, int y, int w, int h, int r, int g, int b, int a) {
    fprintf(trace, "FILL %d %d %d %d %d %d %d %d\n", x, y, w, h, r, g, b, a);
}

static void capture_clip(int x, int y, int w, int h) {
    fprintf(trace, "CLIP %d %d %d %d\n", x, y, w, h);
}

static void capture_unclip(void) {
    fprintf(trace, "UNCLIP\n");
}

static HIMAGE load_picture(const char *p, const byte *b, int n, int f) {
    return (HIMAGE)(int)load_sprite(p);
}

static void set_picture(HIMAGE id, int r, int g, int b, int a) {
    set_sprite((void *)id, r, g, b);
    tint[3] = a;
}

static void capture_pic(int x, int y, int w, int h, const wrect_t *r, int blend) {
    fprintf(trace, "PIC %s %d %d %d %d %d %d %d %d %d %d %d %d %d\n", paths[current_image], x, y, w, h,
            tint[0], tint[1], tint[2], tint[3], r ? r->left : 0, r ? r->top : 0, r ? r->right : 0,
            r ? r->bottom : 0, blend);
}

static void draw_picture(int x, int y, int w, int h, const wrect_t *r) {
    capture_pic(x, y, w, h, r, 0);
}

static void draw_picture_alpha(int x, int y, int w, int h, const wrect_t *r) {
    capture_pic(x, y, w, h, r, 1);
}

// 暂停页直接叠在游戏上。预览时也先画道具栏和同样的灰底，才看得出哪里漏了底色。

static void preview_pause(const char *name, int w, int h) {
    screen_w = w;
    screen_h = h;
    state = 4;
    pause_active = 1;
    math_active = 0;
    books = 2;
    stamina = 80;
    slot = 0;
    items[0] = 5;
    items[1] = 6;
    items[2] = 0;
    preview_x = w / 2;
    preview_y = h / 2 + w / 10;
    begin(name);
    capture_fill(0, 0, w, h, 230, 230, 230, 255);
    draw_hud();
    draw_pause();
    draw_cursor();
}

int main(int argc, char **argv) {
    int i;
    char sprite_path[200];
    ui_enginefuncs_t menu_api;
    ui_globalvars_t vars;
    int pause_only = argc > 1 && strcmp(argv[1], "--pause-only") == 0;
    trace = fopen(pause_only ? "pause-draws.txt" : "preview-draws.txt", "w");
    if (!trace) return 1;
    engine = capture_engine;
    screen_w = 640;
    screen_h = 480;
    capture_engine[E_SPR_SET] = set_sprite;
    capture_engine[E_SPR_GENERIC] = draw_sprite;
    capture_engine[E_MOUSE_POSITION] = preview_pointer;
    capture_engine[E_FILL_BLEND] = capture_fill;
    capture_engine[E_CLIP] = capture_clip;
    capture_engine[E_UNCLIP] = capture_unclip;
    for (i = 0; i < SPR_COUNT; i++) {
        snprintf(sprite_path, sizeof(sprite_path), "sprites/baldi_original/ui/%s.spr", sprite_names[i]);
        sprites[i] = load_sprite(sprite_path);
    }
    for (i = 1; i <= 10; i++) {
        snprintf(sprite_path, sizeof(sprite_path), "sprites/baldi_original/ui/hud_item%d.spr", i);
        item_sprites[i] = load_sprite(sprite_path);
    }
    preview_pause("pause", 640, 480);
    preview_pause("pause-wide", 1280, 720);
    if (pause_only) {
        fclose(trace);
        return 0;
    }
    screen_w = 640;
    screen_h = 480;
    state = pause_active = books = preview_x = preview_y = 0;
    stamina = 100;
    items[0] = items[1] = 0;
    math_active = 1;
    problem = 1;
    math_a = 6;
    math_b = 1;
    begin("math-question");
    draw_math();
    preview_x = 507;
    preview_y = 157;
    begin("math-hover-7");
    draw_math();
    draw_cursor();
    math_mouse(1);
    math_mouse(0);
    preview_x = 557;
    preview_y = 362;
    begin("math-hover-ok");
    draw_math();
    draw_cursor();
    preview_x = preview_y = 0;
    answer_len = 0;
    answer[0] = 0;
    face_talk_started = GetTickCount() - 150;
    face_talk_until = GetTickCount() + 1000;
    begin("math-speaking");
    draw_math();
    face_talk_until = 0;
    problem = 4;
    feedback = 2;
    correct_mask = 3;
    wrong_mask = 4;
    face_mode = 1;
    face_angry_started = GetTickCount() - 2400;
    begin("math-feedback");
    draw_math();
    math_active = 0;
    items[0] = 5;
    items[1] = 6;
    items[2] = 10;
    stamina = 100;
    for (i = 0; i < 3; i++) {
        char frame_name[40];
        slot = i;
        snprintf(frame_name, sizeof(frame_name), "inventory-slot-%d", i + 1);
        begin(frame_name);
        capture_fill(0, 0, 640, 480, 230, 230, 230, 255);
        draw_hud();
    }

    // 同一套空槽换两种底色。要是白底透了，预览图上一眼就能瞧出来。
    slot = 0;
    items[1] = items[2] = 0;
    begin("inventory-white");
    capture_fill(0, 0, 640, 480, 52, 76, 117, 255);
    draw_hud();
    begin("inventory-contrast");
    capture_fill(0, 0, 640, 480, 211, 156, 82, 255);
    draw_hud();
    books = 7;
    stamina = 50;
    begin("stamina-escape");
    capture_fill(0, 0, 640, 480, 230, 230, 230, 255);
    draw_hud();
    stamina = 0;
    begin("stamina-rest");
    capture_fill(0, 0, 640, 480, 230, 230, 230, 255);
    draw_hud();
    books = 0;
    stamina = 100;
    capture_sprite = load_sprite("sprites/baldi_original/baldi.spr");
    begin("capture-face");
    draw_capture(1000);

    // 主菜单用 PNG 走另一套绘制接口。
    memset(&menu_api, 0, sizeof(menu_api));
    memset(&vars, 0, sizeof(vars));
    vars.scrWidth = 640;
    vars.scrHeight = 480;
    eng = &menu_api;
    globals = &vars;
    menu_api.pfnPIC_Set = set_picture;
    menu_api.pfnPIC_Draw = draw_picture;
    menu_api.pfnPIC_DrawTrans = draw_picture_alpha;
    menu_api.pfnFillRGBA = capture_fill;
    for (i = 0; i < IMG_COUNT; i++)
        pictures[i] = load_picture(image_paths[i], NULL, 0, 0);
    for (i = 0; i < SPIN_IMAGES; i++) {
        spin_path(sprite_path, i);
        spin[i] = load_picture(sprite_path, NULL, 0, 0);
    }
    visible = 1;
    begin("startup-warning");
    UI_Redraw(0);
    warning_pending = 0;
    begin("loading");
    loading_page(525);
    begin("loading-profile");
    loading_page(230);
    begin("loading-changelevel");
    solid(0, 0, 640, 480, 255, 255, 255, 255);
    loading_layout(640, 480, 525, loading_sprite, loading_glyph);
    visible = 1;
    page = PAGE_MODE;
    mouse_x = 639;
    mouse_y = 400;
    selected = 0;
    begin("mode-story");
    UI_Redraw(0);
    selected = 1;
    begin("mode-endless");
    UI_Redraw(0);
    fclose(trace);
    return 0;
}
