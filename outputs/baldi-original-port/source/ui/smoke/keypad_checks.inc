// 直接拿 DLL 画出的按键范围去点。1920 × 1017 模拟最大化窗口，专门抓缩放时差一个像素的情况。
{
    static const char *const names[] = {"math_key_7", "math_key_8",     "math_key_9", "math_key_4",
                                        "math_key_5", "math_key_6",     "math_key_1", "math_key_2",
                                        "math_key_3", "math_key_clear", "math_key_0", "math_key_minus",
                                        "math_ok"};
    static const int sizes[][2] = {{640, 480}, {960, 720}, {1280, 720}, {1920, 1017}};
    int hovered_key, other_key, size_index, commands_before, checks = 0;
    const char *question = "M|1|6|1|0|0|0|0|0";
#define KEYPAD(test, message)                                                                                \
    do {                                                                                                     \
        REQUIRE(test, message);                                                                              \
        checks++;                                                                                            \
    } while (0)
#define REPAINT()                                                                                            \
    do {                                                                                                     \
        capture_reset();                                                                                     \
        redraw(0, 0);                                                                                        \
    } while (0)
    for (size_index = 0; size_index < 4; size_index++) {
        test_width = sizes[size_index][0];
        test_height = sizes[size_index][1];
        send_baldi("H|1|2|200|1|0|0|0|0|0");
        REPAINT();
        int plate = fill_event(530 * test_width / 640, 4 * test_height / 480,
                               638 * test_width / 640 - 530 * test_width / 640,
                               44 * test_height / 480 - 4 * test_height / 480, 255, 255, 255, 255);
        int selection = fill_event(570 * test_width / 640, 0, 30 * test_width / 640, 50 * test_height / 480,
                                   255, 0, 0, 255);
        KEYPAD(plate >= 0 && selection > plate && sprite_event("item_slots") > selection,
               "opaque white backing precedes selection and frame even for empty inventory");
        send_baldi(question);
        pointer_x = pointer_y = 0;
        REPAINT();
        for (hovered_key = 0; hovered_key < 13; hovered_key++) {
            int index = sprite_event(names[hovered_key]);
            REQUIRE(index >= 0, "missing keypad sprite");
            draw_event_t button = draw_events[index];

            // 两个对角都要算在同一颗键里，隔壁那颗不能跟着亮。
            pointer_x = button.x + button.w - 1;
            pointer_y = button.y + button.h - 1;
            REPAINT();
            for (other_key = 0; other_key < 13; other_key++)
                REQUIRE(sprite_frame(names[other_key]) == (other_key == hovered_key),
                        "exactly hovered key changes at last scaled pixel");
            pointer_x = button.x;
            pointer_y = button.y;
            REPAINT();
            KEYPAD(sprite_frame(names[hovered_key]) == 1, "first and last scaled pixel select the same key");
            pointer_x = pointer_y = 0;
            REPAINT();
            KEYPAD(sprite_frame(names[hovered_key]) == 0, "moving away restores the original purple sprite");
        }
        send_baldi("C");
    }
    test_width = 640;
    test_height = 480;

    // 先按鼠标后发键盘事件，再反过来试一次。两条路都只能填一个数字。
    send_baldi(question);
    pointer_x = 498;
    pointer_y = 150;
    mouse_event(1);
    key(1, 241, "");
    mouse_event(1);
    REPAINT();
    KEYPAD(sprite_frame("math_key_7") == 1 && text_at(306, "ENTER ANSWER"),
           "pressed state, no input until release");
    mouse_event(0);
    key(0, 241, "");
    REPAINT();
    KEYPAD(text_at(291, "7") && sprite_frame("math_key_7") == 1,
           "duplicate events yield one digit, still highlighted");
    mouse_event(1);
    pointer_x = 540;
    mouse_event(0);
    REPAINT();
    KEYPAD(text_at(291, "7") && sprite_frame("math_key_8") == 1, "dragging to a different key cancels");
    key(1, 241, "");
    mouse_event(1);
    key(0, 241, "");
    mouse_event(0);
    REPAINT();
    KEYPAD(text_at(291, "78"), "key-first delivery adds one digit");
    pointer_x = 498;
    pointer_y = 273;
    mouse_event(1);
    mouse_event(0);
    REPAINT();
    KEYPAD(text_at(306, "ENTER ANSWER"), "C clears the current input");
    pointer_x = 580;
    key(1, 241, "");
    key(0, 241, "");
    pointer_x = 540;
    mouse_event(1);
    mouse_event(0);
    mouse_event(1);
    mouse_event(0);
    REPAINT();
    KEYPAD(text_at(291, "-00"), "minus and consecutive zero clicks");
    pointer_y = 350;
    commands_before = commands;
    mouse_event(1);
    key(1, 241, "");
    REPAINT();
    KEYPAD(sprite_frame("math_ok") == 1 && commands_before == commands, "OK waits for release");
    mouse_event(0);
    key(0, 241, "");
    KEYPAD(commands_before + 1 == commands && !strcmp(last_command, "baldi_answer \"-00\"\n"),
           "OK submits once");
    mouse_event(1);
    pointer_x = 0;
    mouse_event(0);
    KEYPAD(commands_before + 1 == commands, "release outside OK cancels");

    // 按下去还是第一题，松手时已经换题或者合上本子了。
    pointer_x = 498;
    pointer_y = 150;
    mouse_event(1);
    send_baldi("M|2|2|2|0|0|0|0|0");
    mouse_event(0);
    REPAINT();
    KEYPAD(text_at(306, "ENTER ANSWER"), "held key cannot leak into a different question");
    key(1, 241, "");
    send_baldi("C");
    key(0, 241, "");
    send_baldi(question);
    key(1, 241, "");
    key(0, 241, "");
    REPAINT();
    KEYPAD(text_at(291, "7"), "closing mid-click does not swallow the next click");
    send_baldi("M|4|0|0|0|7|0|0|1");
    pointer_y = 350;
    commands_before = commands;
    mouse_event(1);
    mouse_event(0);
    REPAINT();
    KEYPAD(commands_before == commands && sprite_frame("math_ok") == 0, "no active OK after last question");
    send_baldi("C");
    pointer_x = 490;
    pointer_y = 375;
    printf(
        "PASS keypad and inventory: %d checks (13 buttons, four sizes, white plate, input and cancellation)\n",
        checks);
#undef REPAINT
#undef KEYPAD
}
