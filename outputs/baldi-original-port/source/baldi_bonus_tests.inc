// --selftest 换图时插件会重载，先把测到哪一步、错了几项写进一次性文件。
// 中途关游戏也没事，正常启动会清掉上回的请求。
#define QA_REQUEST "baldi-bonus.request"

SaveTestStage(stage)
{
    new stageLine[64];
    formatex(stageLine, charsmax(stageLine), "%d %d %d", stage, g_testChecks, g_testFailures);
    write_file(QA_REQUEST, stageLine, 0);
    log_amx("BALDI_BONUS QA next=%d checks=%d failures=%d", stage, g_testChecks, g_testFailures);
}

ReadTestStage()
{
    if (!file_exists(QA_REQUEST)) return 0;
    new stageLine[64], lineSize, phase[8], checks[16], failures[16];
    read_file(QA_REQUEST, 0, stageLine, charsmax(stageLine), lineSize);
    if (parse(stageLine, phase, charsmax(phase), checks, charsmax(checks), failures, charsmax(failures)) != 3)
        return 0;
    g_testChecks = str_to_num(checks);
    g_testFailures = str_to_num(failures);
    return str_to_num(phase);
}

public TestBonusDeparture()
{
    if (!BaldiCanAct(g_player)) return;
    new phase = ReadTestStage();
    // 1、3 在学校出发，2、4 到彩蛋房验收，5 回学校接着测普通流程。
    if (phase == 1) {
        g_testRunning = true;
        BeginNotebook(g_player, 0);
        SubmitTypedAnswer(g_player, "31718");
        TestCheck(g_destination == SCENE_TESTROOM && g_flowSuspended && g_mistakes == 1,
            "typed_31718_requests_testroom");
        SaveTestStage(2);
    } else if (phase == 3) {
        g_testRunning = true;
        g_mode = 0;
        TestFinishBooks(true);
        TestSealThree(3);
        CheckExits(g_exitPos[3], BaldiNow());
        TestCheck(g_mistakes == 21 && g_failedBooks == 7 && g_state == STATE_WON &&
            g_destination == SCENE_SECRET, "all_wrong_last_exit_requests_secret");
        SaveTestStage(4);
    } else if (phase == 5) {
        delete_file(QA_REQUEST);
        if (file_exists("baldi-selftest.request")) delete_file("baldi-selftest.request");
        set_task(0.5, "RunFlowSelftest", 750);
    }
}

public TestBonusArrival()
{
    if (!BaldiCanAct(g_player)) return;
    new phase = ReadTestStage(), Float:pos[3];
    pev(g_player, pev_origin, pos);
    if (phase == 2 && g_scene == SCENE_TESTROOM) {
        g_testRunning = true;
        new Float:clickerPos[3], Float:enemyPos[3];
        pev(g_bonusFace[0], pev_origin, clickerPos);
        pev(g_bonusFace[1], pev_origin, enemyPos);
        TestCheck(get_distance_f(pos, g_testSpawn) < 3.0 && get_distance_f(clickerPos, g_testFaces[0]) < 0.1 &&
            get_distance_f(enemyPos, g_testFaces[1]) > 3.0, "testroom_spawn_one_static_one_moving");
        CopyVec(enemyPos, pos);
        pos[2] = 37.0;
        pos[0] = -350.0;
        pos[1] = 125.0;
        entity_set_origin(g_player, pos);
        BonusTick();
        TestCheck(get_distance_f(pos, g_bonusGoal) < 0.1, "testroom_visible_player_becomes_target");
        SaveTestStage(3);
        set_task(0.8, "TestBackToSchool", 767);
    } else if (phase == 4 && g_scene == SCENE_SECRET) {
        g_testRunning = true;
        TestCheck(get_distance_f(pos, g_secretSpawn) < 3.0 && !g_bonusPlayed &&
            pev(g_bonusDoor, pev_solid) == SOLID_BSP, "secret_spawn_recording_waits_for_approach");
        new Float:start[3] = { 32.0, 1550.0, 37.0 }, Float:angles[3] = { 0.0, 90.0, 0.0 };
        entity_set_origin(g_player, start);
        set_pev(g_player, pev_v_angle, angles);
        set_pev(g_player, pev_button, IN_ATTACK);
        set_pev(g_player, pev_oldbuttons, 0);
        BonusInput(g_player);
        set_pev(g_player, pev_button, 0);
        TestCheck(g_bonusCloseAt > 0.0 && pev(g_bonusDoor, pev_solid) == SOLID_NOT &&
            !(pev(g_bonusOpenArt, pev_effects) & EF_NODRAW), "secret_aimed_click_opens_door");
        new Float:beyond[3] = { 32.0, 1740.0, 37.0 };
        TestCheck(ClearRoute(start, beyond), "secret_human_hull_crosses_open_door");
        entity_set_origin(g_player, g_secretDoor);
        g_bonusCloseAt = BaldiNow() - 0.01;
        BonusTick();
        TestCheck(pev(g_bonusDoor, pev_solid) == SOLID_NOT, "secret_door_waits_until_clear");
        new Float:desk[3] = { 125.0, 1950.0, 37.0 };
        entity_set_origin(g_player, desk);
        BonusTick();
        new Float:recordingEnd = g_bonusEndAt;
        BonusTick();
        TestCheck(g_bonusPlayed && g_bonusEndAt == recordingEnd && recordingEnd > get_gametime() + 144.0 &&
            pev(g_bonusDoor, pev_solid) == SOLID_BSP, "secret_recording_once_and_door_recloses");
        SaveTestStage(5);
        set_task(1.25, "TestBackToSchool", 767);
    }
}

public TestBackToSchool()
{
    if (!g_testRunning || !g_scene) return;
    FlowMusic(-1);
    engine_changelevel("baldi_original");
}
