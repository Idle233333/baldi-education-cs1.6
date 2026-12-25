// 买枪时 B 和数字键归 CS。学校的道具栏照常画，但不能悄悄再叠一套菜单。
{
    typedef int(__cdecl * mock_key_t)(int);
    mock_key_t key_state = (mock_key_t)GetProcAddress(GetModuleHandleA("client_cs16.dll"), "MockKeyState");
    int count = 0, before, i, key_count_before, hud_draws;
    const char *status = "H|1|3|100|0|5|1|2|0|0|-1";
    draw_event_t baseline_hud[512];
#define PANEL_TEST(t, m)                                                                                     \
    do {                                                                                                     \
        REQUIRE(t, m);                                                                                       \
        count++;                                                                                             \
    } while (0)
#define PANEL_TAP(k, b)                                                                                      \
    do {                                                                                                     \
        key(1, (k), (b));                                                                                    \
        key(0, (k), (b));                                                                                    \
    } while (0)
#define PANEL_DRAW()                                                                                         \
    do {                                                                                                     \
        capture_reset();                                                                                     \
        redraw(0, 0);                                                                                        \
    } while (0)
    PANEL_TEST(key_state != NULL, "original-client mock callback recorder loaded");
    send_baldi("J|0|0|0|0|0|0|0");
    send_baldi(status);
    PANEL_DRAW();
    PANEL_TEST(text_at(441, "") && text_at(442, "") && text_at(66, ""), "no old B hint or custom panel");
    PANEL_TEST(draw_event_count > 0 && draw_event_count < 512, "ordinary inventory draw events captured");
    hud_draws = draw_event_count;
    memcpy(baseline_hud, draw_events, sizeof(*baseline_hud) * hud_draws);
    before = commands;
    key_count_before = key_state(0);
    PANEL_TEST(key(1, 'b', "cmd buy") == 1 && key(0, 'b', "cmd buy") == 1 &&
                   key_state(0) == key_count_before + 2 && key_state(1) == 'b' && key_state(2) == 0,
               "buy is forwarded to original CS callbacks");
    send_baldi("K|1");
    send_baldi(status);
    PANEL_DRAW();
    PANEL_TEST(draw_event_count == hud_draws &&
                   !memcmp(baseline_hud, draw_events, sizeof(*baseline_hud) * hud_draws),
               "native buy state adds no custom draws");
    PANEL_TEST(sprite_rect("item_slots", 512, 0, 128, 67) && sprite_event("hud_item5") >= 0,
               "original three inventory slots preserved");

    // 键盘上 1 到 9 对应同号槽位，0 对应 slot10，按下和松开都要传到原客户端。
    for (i = 0; i < 10; i++) {
        char binding[20];
        int slot_key = '0' + i;
        snprintf(binding, sizeof(binding), "slot%d", i ? i : 10);
        key_count_before = key_state(0);
        PANEL_TEST(key(1, slot_key, binding) == 1 && key_state(0) == key_count_before + 1 &&
                       key_state(1) == slot_key && key_state(2) == 1,
                   "original client receives slot press");
        PANEL_TEST(key(0, slot_key, binding) == 1 && key_state(0) == key_count_before + 2 &&
                       key_state(1) == slot_key && key_state(2) == 0,
                   "original client receives slot release");
    }
    key_count_before = key_state(0);
    PANEL_TAP('b', "cmd buy");
    PANEL_TAP(13, "");
    PANEL_TAP('w', "+forward");
    PANEL_TEST(key_state(0) == key_count_before + 6 && commands == before,
               "native B, Enter and movement paths remain unchanged");
    key_count_before = key_state(0);
    PANEL_TAP(242, "+attack2");
    mouse_event(2);
    mouse_event(0);
    PANEL_TEST(key_state(0) == key_count_before + 2 && commands == before,
               "right click inside buy does not consume school inventory");

    // 第一次 Esc 只收起购买菜单。松手以后再按，才是暂停。
    key_count_before = key_state(0);
    PANEL_TEST(!key(1, 27, "cancelselect") && !key(1, 27, "cancelselect") && key_state(0) == key_count_before,
               "Escape is consumed once before Xash opens the engine menu");
    PANEL_TEST(commands == before + 1 && !strcmp(last_command, "slot10\n"),
               "native slot 10 cancels the CS menu without opening pause");
    send_baldi("K|0");
    PANEL_TEST(!key(0, 27, "cancelselect") && key_state(0) == key_count_before,
               "release follows its original press across K close");
    PANEL_TAP(27, "cancelselect");
    PANEL_TEST(!strcmp(last_command, "baldi_pause\n"), "Escape outside CS menu requests regular pause");
    before = item_uses;
    PANEL_TAP(242, "+attack2");
    PANEL_TEST(item_uses == before + 1, "right-click item returns after native panel");

    // 这里故意补发过期的 K 包。做题时按 5 是交答案，可不是买机枪。
    send_baldi("K|1");
    send_baldi("M|1|2|3|0|0|0|0|0");
    send_baldi("K|1");
    PANEL_TAP('5', "slot5");
    PANEL_TAP(13, "");
    PANEL_TEST(!strcmp(last_command, "baldi_answer \"5\"\n"), "notebook still owns numeric input");
    send_baldi("C");
    PANEL_TAP(27, "");
    PANEL_TEST(!strcmp(last_command, "baldi_pause\n"), "notebook clears stale buy state");
    send_baldi("K|1");
    send_baldi("P|1");
    PANEL_TAP(27, "");
    PANEL_TEST(!strcmp(last_command, "baldi_resume\n"), "pause overrides native menu");
    send_baldi("P|0");
    send_baldi("K|1");
    send_baldi("B|1");
    PANEL_TAP(27, "");
    PANEL_TEST(!strcmp(last_command, "baldi_menu\n"), "secret scene uses original exit");
    send_baldi("B|0");
    send_baldi("K|1");
    send_baldi("L|1");
    before = commands;
    PANEL_TAP(27, "");
    PANEL_TEST(commands == before, "capture still blocks Escape");
    send_baldi(status);
    send_baldi("K|1");
    send_baldi("D|1");
    send_baldi(status);
    PANEL_TAP(27, "");
    PANEL_TEST(!strcmp(last_command, "baldi_pause\n"), "loading clears stale native menu flags");
    send_baldi("K|1");
    ((void_t)secured[5])();
    send_baldi(status);
    PANEL_TAP(27, "");
    PANEL_TEST(!strcmp(last_command, "baldi_pause\n"), "HUD reset clears menu state");
    printf(
        "PASS native buy forwarding: %d checks (original callback recorder, 10 slots, cancel, modal states)\n",
        count);
#undef PANEL_DRAW
#undef PANEL_TAP
#undef PANEL_TEST
}
