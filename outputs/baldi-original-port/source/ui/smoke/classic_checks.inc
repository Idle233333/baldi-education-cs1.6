// 场景切换一路走真实回调。集齐七本只报 7/7，出口在哪儿得自己找。
{
    float view[15] = {0}, movement[8] = {0};
    typedef void(__cdecl * view_fn)(float *);
    typedef void(__cdecl * move_fn)(float, float *, int);
    typedef void(__cdecl * look_fn)(float, float);
    look_fn look_event = (look_fn)GetProcAddress(proxy, "IN_ClientLookEvent");
    CLASSIC(secured[14] && secured[19] && look_event, "secured view, movement and mouse callbacks");
    send_baldi("H|1|7|100|0|0|0|0|3|0|0");
    capture_reset();
    redraw(0, 0);
    CLASSIC(text_at(10, "7/7 Notebooks") && text_at(33, ""), "no final exit counter or direction");
    send_baldi("H|1|7|100|0|0|0|0|0|0|-1");
    capture_reset();
    redraw(0, 0);
    CLASSIC(text_at(10, "7/7 Notebooks") && text_at(33, ""), "no extra text when the escape begins");
    send_baldi("M|1|2|3|0|0|0|0|0");
    {
        const char *digits = "53045009";
        for (; *digits; digits++)
            key(1, *digits, "");
        key(1, 13, "");
    }
    CLASSIC(strstr(last_command, "baldi_answer \"53045009\""), "eight digit code");
    send_baldi("T|2");
    capture_reset();
    redraw(0, 0);
    CLASSIC(text_at(149, "USE THESE TO") && text_at(215, "CEILING!"), "Fliparoo message");
    send_baldi("T|1");
    capture_reset();
    redraw(0, 0);
    CLASSIC(text_at(149, "THIS IS WHERE") && text_at(182, "IT ALL BEGAN"), "test room message");

    // Fliparoo 翻镜头也翻横移。前进速度还是 210，别让 W 把人送回巴迪怀里。
    send_baldi("C");
    send_baldi("F|1");
    ((view_fn)secured[19])(view);
    look_event(3, 4);
    ((move_fn)secured[14])(0.01f, movement, 1);
    CLASSIC(view[5] == 182 && view[10] == 1 && view[14] == -1 && view[6] == 1, "camera roll and axes");
    CLASSIC(movement[1] == -4 && movement[2] == -3 && movement[4] == 210 && movement[5] == -85,
            "inverted view and strafe");
    send_baldi("F|0");
    ((view_fn)secured[19])(view);
    look_event(3, 4);
    ((move_fn)secured[14])(0.01f, movement, 1);
    CLASSIC(view[5] == 2 && movement[1] == 4 && movement[2] == 3 && movement[5] == 85,
            "reset camera and input");
    send_baldi("L|3");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_rect("gameover_5", 120, 40, 400, 400), "rare 99 initial image");
    send_baldi("L|4");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_rect("gameover_5", -680, -760, 2000, 2000) &&
                draw_events[sprite_event("gameover_5")].g == 0,
            "rare 99 zoom red");
    send_baldi("W|0|7|120");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_rect("win", 0, 0, 640, 480) && sprite_event("item_slots") < 0, "original results");
    CLASSIC(!strcmp(last_command, "baldi_results_ready\n"), "Results ready after first draw");

    // 贺图第一次画出来才让服务端播音。连按按键、改分辨率，都不能提前掐断或重播。
    {
        int commands_after_win = commands;
        CLASSIC(key(1, 27, "") == 0 && key(1, 13, "") == 0 && key(1, 'n', "") == 0 && key(1, 241, "") == 0,
                "Results consumes dismissal keys");
        mouse_event(1);
        mouse_event(0);
        key(0, 241, "");
        key(0, 27, "");
        CLASSIC(commands_after_win == commands, "no premature dismissal from held keys or mouse");
        send_baldi("W|0|7|120");
        send_baldi("H|3|7|100|0|0|0|0|3|0|0");
        test_width = 1280;
        test_height = 720;
        capture_reset();
        redraw(0, 0);
        CLASSIC(sprite_rect("win", 160, 0, 960, 720) && fill_event(0, 0, 1280, 720, 255, 255, 255, 255) >= 0,
                "wide Results shows full source on white");
        test_width = 640;
        test_height = 600;
        capture_reset();
        redraw(0, 0);
        CLASSIC(sprite_rect("win", 0, 60, 640, 480) && commands == commands_after_win,
                "tall Results without clipping or restarting audio");
        test_width = 640;
        test_height = 480;
    }
    send_baldi("H|1|0|100|0|0|0|0|0|0|-1");
    send_baldi("B|1");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_event("item_slots") < 0 && key(1, 'w', "+forward") == 1,
            "Secret walk without regular HUD");
    send_baldi("B|2");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_event("item_slots") < 0 && key(1, 27, "") == 0 && !strcmp(last_command, "baldi_menu\n"),
            "test room exit");
    send_baldi("B|0");
    capture_reset();
    redraw(0, 0);
    CLASSIC(sprite_event("item_slots") >= 0, "HUD returns on new school");
}
