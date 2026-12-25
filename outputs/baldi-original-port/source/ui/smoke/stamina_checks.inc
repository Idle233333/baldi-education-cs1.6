// 体力条的纵坐标也跟着宽度缩放，最大化窗口时最容易露馅。
// H 包照旧带上出口数和最终方向，确认 HUD 没把答案提前抖出来。
{
    static const int sizes[][2] = {{640, 480}, {960, 720}, {1280, 720}, {1920, 1017}};
    static const int levels[] = {100, 50, 0, 1, 200};
    int count = 0, size_index, i, j;
    char status[96];
#define BAR_CHECK(test, message)                                                                             \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        count++;                                                                                             \
    } while (0)
    for (size_index = 0; size_index < 4; size_index++) {
        int x, y, w, h;
        test_width = sizes[size_index][0];
        test_height = sizes[size_index][1];
        x = test_width * 3 / 8;
        y = test_width / 128;
        w = test_width / 4;
        h = test_width / 64;

        // 能量棒能把体力顶到 200，画出的绿条可不能跟着长一倍。
        for (i = 0; i < 5; i++) {
            int track, green_bars = 0, warning_glyphs = 0, lower_half_clear = 1;
            int green_width = (w * (levels[i] > 100 ? 100 : levels[i]) + 50) / 100;
            snprintf(status, sizeof(status), "H|1|7|%d|1|0|0|0|%d|0|%d", levels[i], i % 4, i % 4);
            send_baldi(status);
            capture_reset();
            redraw(0, 0);
            track = fill_event(x, y, w, h, 255, 0, 0, 255);
            for (j = 0; j < draw_event_count; j++) {
                draw_event_t *event = &draw_events[j];
                if (event->kind == 2 && event->x == x && event->y == y && event->g == 255) green_bars++;
                if (event->kind == 2 && event->y > test_height / 2) lower_half_clear = 0;
                if (event->kind == 1 && event->y == test_width / 32 && event->r == 255 && event->g == 0 &&
                    event->b == 0)
                    warning_glyphs++;
            }
            BAR_CHECK(track >= 0 && lower_half_clear, "top-centred red background, no lower-left meter");
            BAR_CHECK(green_width
                          ? (green_bars == 1 && fill_event(x, y, green_width, h, 0, 255, 0, 255) > track)
                          : !green_bars,
                      "green width matches stamina, empty is red, boost is capped at full");
            BAR_CHECK(levels[i] ? (warning_glyphs == 0)
                                : (warning_glyphs == 14 && text_at(test_width / 32, "YOU NEED REST!")),
                      "rest warning appears only while exhausted");
            BAR_CHECK(text_at(10 * test_height / 480, "7/7 Notebooks") && text_at(33 * test_height / 480, ""),
                      "notebook count remains without an exit line at every progress step");
        }
    }
    test_width = 640;
    test_height = 480;

    // 跑断气又被校长逮到，两条提示要分开排。
    send_baldi("J|0|0|0|0|0|12|0");
    send_baldi("H|1|7|0|0|0|0|0|3|0|3");
    capture_reset();
    redraw(0, 0);
    BAR_CHECK(text_at(20, "YOU NEED REST!") && text_at(60, "Detention: 12"),
              "rest and detention do not overlap");
    send_baldi("J|0|0|0|0|0|0|0");
    send_baldi("H|1|8|100|0|0|0|0|3|1|1");
    capture_reset();
    redraw(0, 0);
    BAR_CHECK(text_at(10, "8 Notebooks") && text_at(33, ""), "endless notebook counter is unaffected");
    send_baldi("H|1|0|100|0|0|0|0|0|0|-1");
    printf("PASS stamina and escape HUD: %d checks (width scaling, fill, rest, hidden exit progress)\n",
           count);
#undef BAR_CHECK
}
