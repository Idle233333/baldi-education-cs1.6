/* Level1 的 LoadScreen / LAOD。菜单读 PNG，客户端读 SPR，两边按同一套像素坐标画，
 * 宽屏下头像也保持正方形。原版 Baldi_Spin（片段 131）在 48 Hz 下有 49 个关键帧，
 * 0021 要连播两次。多出来的那一帧别去重，巴迪还得在这儿顿一下。 */

#ifndef BALDI_LOADING_H
#define BALDI_LOADING_H
#define SPIN_IMAGES 48
typedef void (*load_blit_fn)(int frame, int x, int y, int w, int h);

static void loading_layout(int width, int height, unsigned long elapsed, load_blit_fn head,
                           load_blit_fn letter) {
    static const char text[] = "LOAD";
    unsigned int sample = (unsigned int)(((unsigned long long)elapsed * 48 / 1000) % 49);
    int frame = (sample > 21) ? sample - 1 : sample;
    float head_scale = (width / 640.0f) * .830160439f;
    int side = (int)(head_scale * 200.0f + .5f);
    float font_scale = head_scale * 48.0f / BALDI_FONT_SIZE;
    float letter_gap = 10.0f * font_scale, text_width = 3 * letter_gap, pen;
    int i, y = (int)(height * .5f - (BALDI_FONT_BASELINE - 9.5f) * font_scale + .5f);
    if (width <= 0 || height <= 0) return;
    head(frame, (width - side) / 2, (height - side) / 2, side, side);
    for (i = 0; i < 4; i++)
        text_width += baldi_font_advance[text[i] - BALDI_FONT_FIRST] * font_scale;
    pen = (width - text_width) * .5f;
    for (i = 0; i < 4; i++) {
        int glyph = text[i] - BALDI_FONT_FIRST;
        letter(glyph, (int)(pen - BALDI_FONT_LEFT * font_scale + .5f), y,
               (int)(BALDI_FONT_WIDTH * font_scale + .5f), (int)(BALDI_FONT_HEIGHT * font_scale + .5f));
        pen += baldi_font_advance[glyph] * font_scale + letter_gap;
    }
}
#endif
