// P 包通知暂停，H 包定时同步。两个都来、只来一个、Esc 一直按住，都得兜住。
{
    int commands_before, uses_before_pause, i;
    const char *running_hud = "H|1|2|80|0|5|1|0|0|0|-1", *paused_hud = "H|4|2|80|0|5|1|0|0|0|-1";
#define PAUSE_DRAW()                                                                                         \
    do {                                                                                                     \
        capture_reset();                                                                                     \
        redraw(0, 0);                                                                                        \
    } while (0)
#define PAUSE_TAP(k)                                                                                         \
    do {                                                                                                     \
        key(1, k, "");                                                                                       \
        key(0, k, "");                                                                                       \
    } while (0)
    test_width = 640;
    test_height = 480;
    pointer_x = 320;
    pointer_y = 304;
    send_baldi(running_hud);
    send_baldi("J|0|0|0|0|0|0|0");
    mouse_event(0);
    commands_before = commands;
    PAUSE_TEST(!key(1, 27, "") && !key(1, 27, "") && commands == commands_before + 1 &&
                   !strcmp(last_command, "baldi_pause\n"),
               "Esc opens once while waiting for P");
    send_baldi("P|1");
    commands_before = commands;
    send_baldi(paused_hud);
    PAUSE_TEST(!key(1, 27, "") && !key(0, 27, "") && commands == commands_before,
               "Esc held through P cannot immediately resume");
    PAUSE_TEST(!reticle && !pointer_captured && ignore_mouse == 1, "hide crosshair and free cursor");
    capture_reset();
    PAUSE_TEST(redraw(0, 0) != 73, "suppress native scope during pause");
    PAUSE_TEST(sprite_event("item_slots") >= 0 && sprite_event("hud_item5") >= 0 &&
                   text_at(10, "2/7 Notebooks"),
               "scene HUD stays visible");
    PAUSE_TEST(sprite_event("pause") < 0 && fill_event(0, 0, 640, 480, 0, 0, 0, 180) < 0,
               "no old icon or blackout");
    PAUSE_TEST(text_at(98, "GAME PAUSE") && text_at(137, "ARE YOU SURE YOU WANT TO QUIT?") &&
                   text_at(177, "YES                         NO"),
               "original COMIC_Pro text and baselines");
    PAUSE_TEST(sprite_rect("pause_yes", 131, 228, 125, 125) && sprite_rect("pause_no", 395, 228, 125, 125),
               "800px width canvas at 4:3");
    PAUSE_TEST(sprite_event("cursor") > sprite_event("pause_no") && !sprite_frame("pause_yes") &&
                   !sprite_frame("pause_no"),
               "PC menu starts with both faces idle");

    // 暂停停的是游戏时间。鼠标挪到谁头上，谁就得接着动。
    for (i = 0; i < 2; i++) {
        const char *hovered_face = i ? "pause_no" : "pause_yes", *idle_face = i ? "pause_yes" : "pause_no";
        pointer_x = i ? 450 : 190;
        PAUSE_DRAW();
        PAUSE_TEST(sprite_frame(hovered_face) == 0 && sprite_frame(idle_face) == 0,
                   "hover starts on frame zero and leaving resets previous button");
        Sleep(86);
        send_baldi(paused_hud);
        PAUSE_DRAW();
        PAUSE_TEST(sprite_frame(hovered_face) > 0 && sprite_frame(hovered_face) < 48 &&
                       sprite_frame(idle_face) == 0,
                   "hover advances on unscaled time despite repeated H");
    }
    commands_before = commands;
    uses_before_pause = item_uses;
    mouse_event(1);
    pointer_x = 190;
    mouse_event(0);
    pointer_x = 320;
    PAUSE_TAP(241);
    PAUSE_TAP(242);
    mouse_event(2);
    mouse_event(0);
    PAUSE_TEST(commands == commands_before && item_uses == uses_before_pause,
               "drag between buttons and outside or secondary click cannot select or use");
    PAUSE_TEST(!key(1, 'w', "+forward") && !key(0, 'w', "+forward") && !key(1, 'b', "cmd buy"),
               "do not move or buy through prompt");
    pointer_x = 450;
    mouse_event(1);
    key(1, 241, "");
    send_baldi("P|1");
    send_baldi(paused_hud);
    PAUSE_TEST(commands == commands_before, "press alone does not resume");
    mouse_event(0);
    key(0, 241, "");
    PAUSE_TAP('y');
    PAUSE_TEST(commands == commands_before + 1 && !strcmp(last_command, "baldi_resume\n"),
               "NO click with duplicate mouse callbacks resolves once");
    send_baldi("P|0");
    send_baldi(running_hud);
    capture_reset();
    PAUSE_TEST(reticle == 1 && pointer_captured && !ignore_mouse && redraw(0, 0) == 73,
               "restore crosshair, mouse and native HUD");
    PAUSE_TEST(sprite_event("pause_yes") < 0 && sprite_event("cursor") < 0 && key(1, 'w', "+forward") == 1 &&
                   key(0, 'w', "+forward") == 1,
               "resume movement without a stale cursor");
    PAUSE_TAP(242);
    PAUSE_TEST(item_uses == uses_before_pause + 1, "item input restored after resume");

    // 有的玩家原本就关了准星。恢复时按之前的配置来，别顺手给他打开。
    reticle = 0;
    ignore_mouse = 1;
    send_baldi(paused_hud);
    PAUSE_DRAW();
    PAUSE_TEST(sprite_event("pause_no") >= 0, "H alone can restore a missed pause packet");
    test_width = 1280;
    test_height = 720;
    pointer_x = 915;
    pointer_y = 460;
    PAUSE_DRAW();
    PAUSE_TEST(sprite_rect("pause_yes", 262, 335, 250, 250) && sprite_rect("pause_no", 790, 335, 250, 250),
               "16:9 buttons keep square aspect");
    PAUSE_TEST(sprite_rect("cursor", 915, 460, 96, 96) && text_at(75, "GAME PAUSE"),
               "widescreen hand and title follow width");
    pointer_x = 375;
    commands_before = commands;
    PAUSE_TAP(241);
    PAUSE_TEST(commands == commands_before + 1 && !strcmp(last_command, "baldi_menu\n"),
               "left face returns to main menu via key-only click");
    send_baldi(running_hud);
    PAUSE_TEST(!reticle && ignore_mouse == 1, "respect prior cvars on H-only resume");
    reticle = 1;
    ignore_mouse = 0;
    send_baldi("P|1");
    commands_before = commands;
    pointer_x = 915;
    mouse_event(1);
    mouse_event(0);
    PAUSE_TEST(commands == commands_before + 1 && !strcmp(last_command, "baldi_resume\n"),
               "widescreen NO via mouse bits only");
    test_width = 640;
    test_height = 480;
    pointer_x = 320;
    pointer_y = 240;
    send_baldi("P|0");
    for (i = 0; i < 5; i++) {
        const int pause_keys[] = {27, 'p', 255, 'n', 'y'};
        send_baldi("P|1");
        commands_before = commands;
        key(1, pause_keys[i], "");
        key(1, pause_keys[i], "");
        key(0, pause_keys[i], "");
        PAUSE_TEST(commands == commands_before + 1 &&
                       !strcmp(last_command, i == 4 ? "baldi_menu\n" : "baldi_resume\n"),
                   "keyboard controls resolve once per pause");
        send_baldi("P|0");
    }
    send_baldi("M|1|1|2|0|0|0|0|0");
    commands_before = commands;
    PAUSE_TAP(27);
    PAUSE_DRAW();
    PAUSE_TEST(commands == commands_before && sprite_event("thinkpad") >= 0 && sprite_event("pause_yes") < 0,
               "notebook owns input during learning");
    send_baldi("C");
    send_baldi("P|1");
    ((void_t)secured[5])();
    PAUSE_TEST(reticle == 1 && pointer_captured && !ignore_mouse, "reset clears pause focus");
    send_baldi(running_hud);
#undef PAUSE_TAP
#undef PAUSE_DRAW
}
