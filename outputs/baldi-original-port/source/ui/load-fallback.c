/* 读图时 Xash 会停掉菜单回调，改画位图。拿 HUD 现有的调色板和同一份布局做张底图。
 * lambda.bmp 只盖在模组目录，别动引擎的原图。 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "../original-fonts/comic-metrics.h"
#include "loading.h"

static unsigned char *face, *letters, *canvas;
static int width;

// SPR 的前 42 字节是文件头和颜色数，后面紧跟 256 组 RGB。每帧再跳过 20 字节的帧头。
enum { PALETTE_OFFSET = 42, PIXEL_BLOCK = PALETTE_OFFSET + 256 * 3, FRAME_HEADER = 20 };

static unsigned char *read_sprite(const char *file, int w, int h, int count) {
    FILE *f = fopen(file, "rb");
    size_t file_size = PIXEL_BLOCK + count * (FRAME_HEADER + w * h);
    unsigned char *bytes = malloc(file_size);
    if (!f || !bytes || fread(bytes, 1, file_size, f) != file_size || memcmp(bytes, "IDSP", 4) ||
        bytes[28] != count || bytes[40] != 0 || bytes[41] != 1) {
        fprintf(stderr, "unexpected sprite %s\n", file);
        exit(1);
    }
    fclose(f);
    return bytes;
}

static void stamp(const unsigned char *sprite, int source_w, int source_h, int frame, int x, int y, int w,
                  int h) {
    const unsigned char *pixels =
        sprite + PIXEL_BLOCK + frame * (FRAME_HEADER + source_w * source_h) + FRAME_HEADER;
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++) {
            // 255 是透明色。BMP 从底往上写，蓝色通道排在最前。
            int color_index = pixels[(j * source_h / h) * source_w + i * source_w / w];
            if (color_index == 255) continue;
            unsigned char *dst = canvas + ((479 - y - j) * width + x + i) * 3;
            for (int c = 0; c < 3; c++)
                dst[c] = sprite == letters ? 0 : sprite[PALETTE_OFFSET + color_index * 3 + 2 - c];
        }
}

static void face_draw(int frame, int x, int y, int w, int h) {
    stamp(face, 128, 128, frame, x, y, w, h);
}

static void type_draw(int frame, int x, int y, int w, int h) {
    stamp(letters, 32, 40, frame, x, y, w, h);
}

static void save(const char *name, int w, int h, int bits, const unsigned char *pixels) {
    int bytes = w * h * bits / 8;
    unsigned char header[54] = {'B', 'M'};
    uint32_t size = 54 + bytes, offset = 54, info = 40;
    memcpy(header + 2, &size, 4);
    memcpy(header + 10, &offset, 4);
    memcpy(header + 14, &info, 4);
    memcpy(header + 18, &w, 4);
    memcpy(header + 22, &h, 4);
    header[26] = 1;
    header[28] = bits;
    memcpy(header + 34, &bytes, 4);
    FILE *f = fopen(name, "wb");
    if (!f || fwrite(header, 1, 54, f) != 54 || fwrite(pixels, 1, bytes, f) != (size_t)bytes || fclose(f))
        exit(2);
}

int main(int argc, char **argv) {
    unsigned char transparent[8 * 8 * 4] = {0};
    if (argc != 3) return 1;
    face = read_sprite(argv[1], 128, 128, 48);
    letters = read_sprite(argv[2], 32, 40, 95);
    save("lambda.bmp", 8, 8, 32, transparent);
    for (width = 640; width <= 852; width += 212) {
        canvas = malloc(width * 480 * 3);
        if (!canvas) return 1;
        memset(canvas, 255, width * 480 * 3);
        loading_layout(width, 480, 525, face_draw, type_draw);
        save(width == 640 ? "load4x3.bmp" : "load16x9.bmp", width, 480, 24, canvas);
        free(canvas);
    }
    free(face);
    free(letters);
    return 0;
}
