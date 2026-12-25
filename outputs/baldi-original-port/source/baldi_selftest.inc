// 只有启动器写了测试请求才会跑。--selftest 用一次就清，正常开局不走这里。
// 用编译好的 Pawn 和当前地图实体实测，测完重置这一局。
new g_testChecks, g_testFailures;
new Float:g_testPausedAt, Float:g_testCaughtAt;
new bool:g_testWalking, bool:g_testHullSent, g_testPackHook, Float:g_testDownAt;
#include "baldi_exit_tests.inc"

TestCheck(bool:condition, const label[])
{
    g_testChecks++;
    if (!condition) g_testFailures++;
    log_amx("BALDI_TEST %s %s", condition ? "PASS" : "FAIL", label);
}

TestAnswer(bool:correct)
{
    new answer[32];
    num_to_str(correct ? g_correct : 99999, answer, charsmax(answer));
    SubmitTypedAnswer(g_player, answer);
}

MaybeRunSelftest()
{
    if (g_testRunning) return;
    if (file_exists("baldi-results-selftest.request")) {
        delete_file("baldi-results-selftest.request");
        g_testRunning = true;
        g_testResultsOnly = true;
        g_testExit = 3;
        set_task(0.6, "TestExitApproach", 761);
        return;
    }
    if (file_exists("baldi-bonus.request")) {
        if (!task_exists(765)) set_task(0.6, "TestBonusDeparture", 765);
        return;
    }
    if (!file_exists("baldi-selftest.request")) return;
    delete_file("baldi-selftest.request");
    set_task(1.0, "RunFlowSelftest", 750);
}

public RunFlowSelftest()
{
    if (!BaldiCanAct(g_player) || g_testRunning) return;
    g_testRunning = true;
    StartRun(g_player);
    g_mode = 0;
    TestCheck(cvar_exists("gl_overbright") && get_cvar_num("gl_overbright") == 0,
        "wall_texture_overbright_disabled_in_game");
    TestCheck(BaldiCanAct(g_player) && !(pev(g_player, pev_flags) & FL_FROZEN),
        "opening_wasd_movement_unfrozen");
    ApplyOriginalMovement(g_player);
    new Float:testSpeed;
    pev(g_player, pev_maxspeed, testSpeed);
    TestCheck(testSpeed > 0.0, "opening_movement_speed_positive");
    TestCheck(g_collected == 0 && !g_aggressive && g_question == -1, "initial_story_state");
    TestCheck(is_valid_ent(g_tutor) && !(pev(g_tutor, pev_effects) & EF_NODRAW),
        "opening_tutor_visible");
    TestCheck(is_valid_ent(g_teacher) && pev(g_teacher, pev_solid) == SOLID_NOT,
        "chasing_baldi_initially_inactive");
    new doorCount, regular = -1, yellow = -1, actorCount;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        if (is_valid_ent(g_doorBody[i]) && is_valid_ent(g_doorOpenArt[i])) doorCount++;
        if (g_originalDoorSwing[i]) yellow = i; else regular = i;
    }
    for (new i = 0; i < NPC_COUNT; i++)
        if (is_valid_ent(g_npc[i]) && is_valid_ent(g_npcArt[i])) actorCount++;
    TestCheck(doorCount == ORIGINAL_DOOR_COUNT, "all_original_door_states_loaded");
    TestCheck(actorCount == 6, "all_six_original_npc_entities_loaded");

    if (regular >= 0) {
        DoorOpen(regular, g_player);
        TestCheck(pev(g_doorBody[regular], pev_solid) == SOLID_NOT && g_doorShown[regular] == 1,
            "ordinary_door_opens_and_removes_collision");
        entity_set_origin(g_player, g_originalDoorCenter[regular]);
        g_doorOpenUntil[regular] = BaldiNow() - 0.01;
        DoorApply(regular);
        TestCheck(pev(g_doorBody[regular], pev_solid) == SOLID_NOT && g_doorShown[regular] == 1,
            "door_waits_until_player_clears_threshold");
        entity_set_origin(g_player, g_spawn);
        g_doorOpenUntil[regular] = BaldiNow() - 0.01;
        DoorApply(regular);
        TestCheck(pev(g_doorBody[regular], pev_solid) == SOLID_BSP && g_doorShown[regular] == 0,
            "ordinary_door_closes_and_restores_collision");
    }
    if (yellow >= 0) TestCheck(DoorIsLocked(g_doorBody[yellow]),
    "yellow_door_locked_before_two_books");

    ExecuteHamB(Ham_TakeDamage, g_tutor, g_player, g_player, ACTOR_KO_DAMAGE, DMG_BULLET);
    BeginNotebook(g_player, 0);
    TestCheck(g_collected == 1 && g_question == 0 && g_flowSuspended,
        "notebook_count_and_world_pause_on_pickup");
    set_task(0.3, "ContinueFlowSelftest", 753);
}

public ContinueFlowSelftest()
{
    if (!g_player || !is_user_alive(g_player) || g_question != 0) {
        g_testRunning = false;
        return;
    }
    TestCheck(g_teacherDown && floatabs(g_teacherReviveAt - BaldiNow() - 30.0) < 0.01,
        "notebook_freezes_actor_revival_clock");
    // 把巴迪叫起来，题号和已经答过的题都得原样留着。
    ReviveTeacher(BaldiNow());
    new yellow = -1;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++)
        if (g_originalDoorSwing[i]) yellow = i;
    for (new i = 0; i < 3; i++) TestAnswer(true);
    TestCheck(g_problem == 3 && g_correctMask == 7 && !g_aggressive && g_mathFeedback == 1,
        "first_notebook_all_correct_result");
    FinishNotebook();
    TestCheck(g_pickupAvailable[REWARD_QUARTER] && !g_flowSuspended && g_question == -1,
        "original_reward_quarter_and_world_resume");

    BeginNotebook(g_player, 1);
    TestAnswer(true);
    TestAnswer(true);
    TestCheck(g_problem == 2 && g_mathOp == 2, "second_book_third_problem_impossible");
    TestAnswer(true);
    TestCheck(g_aggressive && g_wrongMask == 4 && g_bookWrong == 1,
        "impossible_answer_starts_spoop");
    TestCheck(pev(g_tutor, pev_effects) & EF_NODRAW ? true : false, "opening_tutor_hidden_in_spoop");
    TestCheck(pev(g_teacher, pev_solid) == SOLID_NOT && !(pev(g_art, pev_effects) & EF_NODRAW),
        "pursuing_baldi_activated");
    FinishNotebook();
    if (yellow >= 0) {
        DoorApply(yellow);
        TestCheck(!DoorIsLocked(g_doorBody[yellow]) && pev(g_doorBody[yellow], pev_solid) == SOLID_NOT,
            "yellow_door_passable_after_two_books");
        DoorLock(g_doorBody[yellow], 15.0);
        TestCheck(DoorIsLocked(g_doorBody[yellow]) && g_doorShown[yellow] == 2,
            "yellow_lock_uses_original_locked_state");
        DoorUnlock(g_doorBody[yellow]);
    }

    CollectOriginalItem(1);
    CollectOriginalItem(4);
    CollectOriginalItem(5);
    TestCheck(g_items[0] == 1 && g_items[1] == 4 && g_items[2] == 5,
        "three_inventory_slots_fill_in_order");
    g_itemSelected = 1;
    CollectOriginalItem(9);
    TestCheck(g_items[0] == 1 && g_items[1] == 9 && g_items[2] == 5,
        "full_inventory_overwrites_selected_slot");
    for (new book = 2; book < BOOKS; book++) {
        BeginNotebook(g_player, book);
        for (new question = 0; question < 3; question++) TestAnswer(true);
        FinishNotebook();
    }
    TestCheck(g_collected == BOOKS && g_state == STATE_PLAYING, "seven_notebooks_enter_finale");
    new Float:point[3];
    for (new i = 0; i < 3; i++) {
        for (new axis = 0; axis < 3; axis++)
            point[axis] = (g_flowNearExitMins[i][axis] + g_flowNearExitMaxs[i][axis]) * 0.5;
        CheckExits(point, BaldiNow());
        TestCheck(g_exitCount == i + 1 && g_state == STATE_PLAYING,
            "first_three_exits_close_without_winning");
    }
    for (new axis = 0; axis < 3; axis++)
        point[axis] = (g_flowExitMins[3][axis] + g_flowExitMaxs[3][axis]) * 0.5;
    CheckExits(point, BaldiNow());
    TestCheck(g_state == STATE_WON, "fourth_exit_wins_story");

    StartRun(g_player);
    g_mode = 1;
    for (new book = 0; book < 3; book++) {
        BeginNotebook(g_player, book);
        TestAnswer(true);
        TestAnswer(true);
        TestCheck((g_mathOp == 2) == (book == 1), "endless_impossible_problem_only_in_book_two");
        TestAnswer(true);
        FinishNotebook();
    }
    for (new more = 3; more < BOOKS; more++) {
        BeginNotebook(g_player, more);
        TestAnswer(true);
        TestAnswer(true);
        TestAnswer(true);
        FinishNotebook();
    }
    CheckExits(g_exitPos[0], BaldiNow());
    TestCheck(g_collected == BOOKS && !g_finale && !g_exitCount && g_state == STATE_PLAYING,
        "endless_does_not_start_escape");
    TestOriginalItemsAndNpcs();
    TestAimedOriginalItems();
    TestNpcPunishmentContacts();
    StartRun(g_player);
    g_mode = 0;
    new Float:probe[3];
    CopyVec(g_spawn, probe);
    probe[1] += 128.0;
    entity_set_origin(g_teacher, probe);
    UpdateArt(probe, 4.0);
    ActivateSpoop();
    g_stunned = BaldiNow() + 5.0;
    set_task(0.5, "TestChaseDimensions", 754);
}

public TestChaseDimensions()
{
    new Float:pos[3], Float:scale, Float:body[3], Float:tutorScale;
    TestCheck(floatabs(strtof("0.40960000610351566") - 0.4096) < 0.000001,
        "scene_long_decimal_scale_parses_without_overflow");
    TestCheck(floatabs(strtof("14.712000000000003") - 14.712) < 0.00001,
        "scene_long_decimal_anchor_parses_without_overflow");
    pev(g_art, pev_origin, pos);
    pev(g_art, pev_scale, scale);
    pev(g_teacher, pev_origin, body);
    pev(g_tutor, pev_scale, tutorScale);
    log_amx("BALDI_SIZE art=%d scale=%.6f origin_z=%.3f body_z=%.3f tutor_scale=%.6f art_effects=%d body_effects=%d",
        g_art, scale, pos[2], body[2], tutorScale, pev(g_art, pev_effects), pev(g_teacher, pev_effects));
    TestCheck(floatabs(scale - tutorScale) < 0.001, "chasing_baldi_uses_original_tutor_scale");
    TestCheck(floatabs(pos[2] - body[2] - 14.712) < 0.01,
        "chasing_baldi_keeps_original_vertical_anchor");
    TestCheck(pos[2] + 128.0 * scale < 127.0, "chasing_baldi_sprite_stays_below_original_ceiling");
    TestCheck((pev(g_teacher, pev_effects) & EF_NODRAW) != 0 && (pev(g_art, pev_effects) & EF_NODRAW) == 0,
        "chasing_baldi_draws_only_the_scaled_art");
    // 原版追逐的五帧都是 256 像素高。尺子举起来可以，老师别跟着长个。
    new bool:framesStable = true, Float:frame;
    for (new i = 0; i < 5; i++) {
        UpdateArt(body, float(i));
        pev(g_art, pev_origin, pos);
        pev(g_art, pev_scale, scale);
        pev(g_art, pev_frame, frame);
        if (floatabs(frame - float(i)) > 0.01 || floatabs(scale - tutorScale) > 0.001 ||
            floatabs(pos[2] - body[2] - 14.712) > 0.01 || pos[2] + 128.0 * scale >= 127.0) framesStable = false;
    }
    TestCheck(framesStable, "all_five_chase_and_ruler_frames_keep_original_size");
    TestNativeShots();
    TestDoorGunplay();
    TestNpcGunplay();
    TestEntrancePanels();
    set_task(0.3, "TestAWP", 768);
}

StartBullyWalkTest()
{
    g_mode = 0;
    new Float:from[3] = { 0.0, -1100.0, 37.0 }, Float:gate[3] = { 0.0, -1000.0, 37.0 };
    entity_set_origin(g_player, from);
    ActivateSpoop();
    ActivateBully(gate);
    g_testHullSent = false;
    g_testWalking = true;
    g_testPackHook = register_forward(FM_AddToFullPack, "TestBullyPack", 1);
    set_task(0.6, "TestEmptyContact", 757);
}

// 服务端挡住还不够，客户端做移动预测时也得收到恶霸的碰撞箱。
public TestBullyPack(packet, e, ent, host, flags, player, pset)
{
    if (host != g_player || ent != g_npc[NPC_BULLY] || !get_orig_retval()) return FMRES_IGNORED;
    new Float:mins[3], Float:maxs[3];
    get_es(packet, ES_Mins, mins);
    get_es(packet, ES_Maxs, maxs);
    if (get_es(packet, ES_Solid) == SOLID_BBOX && get_es(packet, ES_ModelIndex) == g_bullyHullIndex &&
        get_distance_f(mins, g_bullyMins) < 0.1 && get_distance_f(maxs, g_bullyMaxs) < 0.1 &&
        !(get_es(packet, ES_Effects) & EF_NODRAW) && get_es(packet, ES_RenderAmt) == 0) g_testHullSent = true;
    return FMRES_IGNORED;
}

TestDriveMovement(id)
{
    // 只给速度。脚下踩着什么、前面撞上谁，留给引擎照常算。
    new Float:velocity[3];
    pev(id, pev_velocity, velocity);
    velocity[0] = 0.0;
    velocity[1] = 200.0;
    if (g_testExit >= 0) {
        velocity[1] = 0.0;
        velocity[g_entranceAxis[g_testExit]] = 200.0 * g_exitDir[g_testExit];
    }
    set_pev(id, pev_velocity, velocity);
}

public TestEmptyContact()
{
    unregister_forward(FM_AddToFullPack, g_testPackHook, 1);
    g_testPackHook = 0;
    new Float:contactPos[3];
    pev(g_player, pev_origin, contactPos);
    log_amx("BALDI_BLOCK empty y=%.2f touching=%d sent=%d", contactPos[1], g_bullyTouching, g_testHullSent);
    TestCheck(g_testHullSent, "bully_collision_box_sent_to_client_prediction");
    TestCheck(g_bullyActive && g_bullyTouching && contactPos[1] > -1090.0 && contactPos[1] < -1067.0,
        "empty_inventory_player_walk_stops_at_bully");
    CollectOriginalItem(5);
    CollectOriginalItem(2);
    set_task(0.8, "TestPaidContact", 758);
}

public TestPaidContact()
{
    g_testWalking = false;
    new Float:contactPos[3], count;
    pev(g_player, pev_origin, contactPos);
    for (new i = 0; i < 3; i++)
        if (OriginalItemInSlot(i)) count++;
    log_amx("BALDI_BLOCK paid y=%.2f remaining=%d", contactPos[1], count);
    TestCheck(!g_bullyActive && count == 1 && contactPos[1] > -1000.0 &&
        pev(g_npc[NPC_BULLY], pev_solid) == SOLID_NOT,
        "bully_takes_one_item_during_continuous_contact_and_lets_player_walk_through");
    StartRun(g_player);
    ActivateSpoop();
    g_npcsStarted = true;
    new Float:farSide[3] = { 0.0, -1100.0, 37.0 }, Float:across[3] = { 0.0, -900.0, 37.0 };
    contactPos[0] = 0.0;
    contactPos[1] = -1000.0;
    contactPos[2] = 37.0;
    entity_set_origin(g_player, farSide);
    ActivateBully(contactPos);
    HitNpc(g_npc[NPC_BULLY], g_player, ACTOR_KO_DAMAGE);
    new bullyTrace = create_tr2(), Float:fraction;
    engfunc(EngFunc_TraceHull, farSide, across, DONT_IGNORE_MONSTERS, HULL_HUMAN, g_player, bullyTrace);
    get_tr2(bullyTrace, TR_flFraction, fraction);
    TestCheck(fraction >= 0.999 && !g_bullyActive && g_npcDown[NPC_BULLY],
        "downed_bully_releases_empty_inventory_player");
    g_npcReviveAt[NPC_BULLY] = BaldiNow();
    NpcsTick(farSide, BaldiNow());
    pev(g_npc[NPC_BULLY], pev_origin, contactPos);
    TestCheck(g_bullyActive && get_distance_f(contactPos, farSide) >= 128.0 &&
        pev(g_npc[NPC_BULLY], pev_solid) == SOLID_BBOX,
        "bully_recovers_without_spawning_inside_standing_player");
    free_tr2(bullyTrace);

    StartRun(g_player);
    // 迎宾巴迪和追人的巴迪共用倒地状态。躺着切阶段，站起来也只能有一个。
    new beforeReward = cs_get_user_money(g_player);
    ExecuteHamB(Ham_TakeDamage, g_tutor, g_player, g_player, ACTOR_KO_DAMAGE, DMG_BULLET);
    TestCheck(g_teacherDown && floatabs(g_teacherReviveAt - BaldiNow() - 30.0) < 0.01,
        "tutor_uses_thirty_second_clock");
    g_teacherReviveAt = BaldiNow();
    TeacherThink(g_teacher);
    TestCheck(!g_teacherDown && !(pev(g_tutor, pev_effects) & EF_NODRAW) && (pev(g_art, pev_effects) & EF_NODRAW) &&
        pev(g_teacher, pev_solid) == SOLID_NOT && g_teacherDamage == 0.0,
        "revived_tutor_does_not_start_chase");
    ExecuteHamB(Ham_TakeDamage, g_tutor, g_player, g_player, ACTOR_KO_DAMAGE, DMG_BULLET);
    TestCheck(cs_get_user_money(g_player) == beforeReward + 1000,
        "reward_rearms_once_after_revival");
    ActivateSpoop();
    g_teacherReviveAt = BaldiNow();
    TeacherThink(g_teacher);
    TestCheck(!g_teacherDown && (pev(g_tutor, pev_effects) & EF_NODRAW) && !(pev(g_art, pev_effects) & EF_NODRAW) &&
        pev(g_teacher, pev_solid) == SOLID_NOT,
        "tutor_knockdown_recovers_as_single_pursuer_after_story_change");

    // 上面直接调了复活时间。这里七个人一起倒，老老实实等满三十秒。
    StartRun(g_player);
    g_mode = 0;
    contactPos[0] = 0.0;
    contactPos[1] = -1900.0;
    contactPos[2] = 37.0;
    entity_set_origin(g_player, contactPos);
    ActivateSpoop();
    g_npcsStarted = true;
    new Float:gate[3] = { 0.0, -1000.0, 37.0 };
    ActivateBully(gate);
    g_testDownAt = BaldiNow();
    ExecuteHamB(Ham_TakeDamage, g_teacher, g_player, g_player, ACTOR_KO_DAMAGE, DMG_BULLET);
    for (new i = 0; i < NPC_COUNT; i++) {
        set_pev(g_npcArt[i], pev_effects, 0);
        HitNpc(g_npc[i], g_player, ACTOR_KO_DAMAGE);
    }
    log_amx("BALDI_REVIVE start=%.3f teacher_due=%.3f", g_testDownAt, g_teacherReviveAt);
    set_task(29.0, "TestBeforeRevival", 759);
    set_task(30.5, "TestAfterRevival", 760);
}

public TestBeforeRevival()
{
    new bool:allDown = g_teacherDown && !g_bullyActive && pev(g_teacher, pev_solid) == SOLID_NOT;
    for (new i = 0; i < NPC_COUNT; i++)
        if (!g_npcDown[i] || pev(g_npc[i], pev_solid) != SOLID_NOT) allDown = false;
    log_amx("BALDI_REVIVE elapsed=%.3f all_down=%d", BaldiNow() - g_testDownAt, allDown);
    TestCheck(allDown && BaldiNow() - g_testDownAt < 30.0,
        "all_seven_inert_before_real_thirty_second_deadline");
}

public TestAfterRevival()
{
    new model[96], Float:angles[3], Float:scale;
    pev(g_art, pev_model, model, charsmax(model));
    pev(g_art, pev_angles, angles);
    pev(g_art, pev_scale, scale);
    new bool:allUp = !g_teacherDown && g_teacherReviveAt == 0.0 && g_teacherDamage == 0.0 &&
        pev(g_teacher, pev_solid) == SOLID_NOT && equal(model, BALDI_MODEL) && !(pev(g_art, pev_effects) & EF_NODRAW) &&
        vector_length(angles) < 0.01 && floatabs(scale - g_baldiScale) < 0.001 && g_bullyActive;
    for (new i = 0; i < NPC_COUNT; i++)
        if (g_npcDown[i] || g_npcReviveAt[i] > 0.0) allUp = false;
    log_amx("BALDI_REVIVE elapsed=%.3f all_up=%d", BaldiNow() - g_testDownAt, allUp);
    TestCheck(allUp && BaldiNow() - g_testDownAt >= 30.0,
        "all_seven_revive_after_real_thirty_seconds");
    StartRun(g_player);
    g_mode = 0;
    CmdPauseBaldi(g_player);
    g_testPausedAt = BaldiNow();
    set_task(0.3, "FinishFlowSelftest", 751);
}

public FinishFlowSelftest()
{
    if (!g_player || !is_user_alive(g_player)) {
        g_testRunning = false;
        return;
    }
    TestCheck(g_paused && g_flowSuspended && floatabs(BaldiNow() - g_testPausedAt) < 0.001,
        "pause_freezes_world_clock_across_real_frames");
    CmdResumeBaldi(g_player);
    TestCheck(!g_paused && !g_flowSuspended && floatabs(BaldiNow() - g_testPausedAt) < 0.1,
        "resume_preserves_world_deadlines");
    // 从抓不到的位置再挪近 15 个单位，等突脸和死亡动画按实际时间往下走。
    ActivateSpoop();
    new Float:nearby[3];
    pev(g_player, pev_origin, nearby);
    nearby[1] += 39.0;
    entity_set_origin(g_teacher, nearby);
    g_nextSlap = BaldiNow() + 1.0;
    g_moveUntil = BaldiNow() - 0.1;
    TeacherThink(g_teacher);
    TestCheck(g_state == STATE_PLAYING, "teacher_does_not_catch_outside_original_trigger");
    nearby[1] -= 15.0;
    entity_set_origin(g_teacher, nearby);
    g_testRare = true;
    g_testCaughtAt = get_gametime();
    TeacherThink(g_teacher);
    TestCheck(g_state == STATE_LOST && g_lossPhase == LOSS_FACE && is_user_alive(g_player),
        "contact_starts_face_before_native_death");
    set_task(0.5, "TestFaceStage", 755);
    set_task(2.0, "TestNativeDeath", 756);
}

public TestFaceStage()
{
    if (!g_testRunning) return;
    TestCheck(g_lossPhase == LOSS_FACE && is_user_alive(g_player) && !BaldiCanAct(g_player),
        "face_visible_while_player_is_frozen_and_alive");
}

public TestNativeDeath()
{
    if (!g_testRunning) return;
    TestCheck(g_lossPhase == LOSS_DEATH && !is_user_alive(g_player) &&
        pev(g_player, pev_deadflag) != DEAD_NO && pev(g_player, pev_sequence) > 0,
        "native_cs_death_sequence_runs_after_face");
}

FinishCaptureSelftest()
{
    if (!g_testRunning) return;
    TestCheck(!is_user_alive(g_player) && get_gametime() - g_testCaughtAt >= FACE_SECONDS + DEATH_SECONDS - 0.05,
        "return_to_menu_waits_for_native_death");
    log_amx("BALDI_TEST_RESULT checks=%d failures=%d", g_testChecks, g_testFailures);
    g_testRunning = false;
    if (file_exists("baldi-selftest.menu")) delete_file("baldi-selftest.menu");
}

// 按 F6 的方式拿 AWP，让引擎走 PrimaryAttack。迎宾和追逐共用复活计时，
// 两种形态分开开局测，别让前一枪给后一枪背锅。
public TestAWP()
{
    if (!g_testRunning || !is_user_alive(g_player)) return;
    StartRun(g_player);
    CmdAWP(g_player);
    new initialMoney = cs_get_user_money(g_player);
    new awpEntity = find_ent_by_owner(-1, "weapon_awp", g_player);
    TestCheck(awpEntity > 0, "awp_primary_available");
    if (awpEntity > 0) {
        new Float:target[3] = { 0.0, -1000.0, 37.0 }, Float:from[3] = { 0.0, -1080.0, 37.0 };
        new Float:aim[3];
        CopyVec(g_flowTutorCenter, from);
        from[0] += 14.75;
        from[1] -= 64.0;
        from[2] = 37.0;
        CopyVec(g_flowTutorCenter, aim);
        aim[0] = from[0];
        TestAimAt(from, aim);
        set_pev(g_player, pev_punchangle, g_zero);
        new startingClip = cs_get_weapon_ammo(awpEntity);
        ExecuteHamB(Ham_Weapon_PrimaryAttack, awpEntity);
        TestCheck(g_teacherDown && cs_get_weapon_ammo(awpEntity) == startingClip - 1 && !g_aggressive &&
            floatabs(g_teacherReviveAt - BaldiNow() - 30.0) < 0.01, "awp_one_hit_tutor");
        SchoolHit(g_tutor, g_player, 600.0, DMG_BULLET);
        TestCheck(cs_get_user_money(g_player) == initialMoney + 500, "tutor_reward_exactly_once");

        StartRun(g_player);
        ActivateSpoop();
        g_npcsStarted = true;
        TestCheck(cs_get_user_money(g_player) == initialMoney, "new_run_resets_account");
        from[0] = 0.0;
        from[1] = -1080.0;
        CopyVec(target, aim);
        aim[2] = 58.0;
        entity_set_origin(g_teacher, target);
        TestAimAt(from, aim);
        set_pev(g_player, pev_punchangle, g_zero);
        ExecuteHamB(Ham_Weapon_PrimaryAttack, awpEntity);
        TestCheck(g_teacherDown && cs_get_weapon_ammo(awpEntity) == startingClip - 2 &&
            floatabs(g_teacherReviveAt - BaldiNow() - 30.0) < 0.01, "awp_one_hit_chasing_teacher");
        SchoolHit(g_teacher, g_player, 600.0, DMG_BULLET);
        TestCheck(cs_get_user_money(g_player) == initialMoney + 500, "teacher_reward_exactly_once");
        for (new i = 0; i < NPC_COUNT; i++) {
            if (i == NPC_BULLY) ActivateBully(target);
            else {
                entity_set_origin(g_npc[i], target);
                set_pev(g_npcArt[i], pev_effects, 0);
                UpdateNpcArt(i);
            }
            TestAimAt(from, aim);
            set_pev(g_player, pev_punchangle, g_zero);
            ExecuteHamB(Ham_Weapon_PrimaryAttack, awpEntity);
            log_amx("BALDI_AWP npc=%d down=%d spent=%d", i, g_npcDown[i], startingClip - cs_get_weapon_ammo(awpEntity));
            TestCheck(cs_get_weapon_ammo(awpEntity) == startingClip - 3 - i && g_npcDown[i] &&
                pev(g_npc[i], pev_solid) == SOLID_NOT && !g_shotWeapon &&
                floatabs(g_npcReviveAt[i] - BaldiNow() - 30.0) < 0.01, "awp_one_hit_visible_npc");
            SchoolHit(g_npc[i], g_player, 600.0, DMG_BULLET);
            TestCheck(cs_get_user_money(g_player) == initialMoney + (i + 2) * 500,
                "npc_reward_exactly_once");
        }
    }
    TestSchoolGear();
}

#include "baldi_gear_tests.inc"

TestNativeShots()
{
    new weapon = find_ent_by_owner(-1, "weapon_ak47", g_player);
    TestCheck(weapon > 0, "native_primary_available_for_impact_test");
    if (!weapon) return;
    new Float:aim[3], Float:actor[3], Float:pose[3], Float:angles[3];
    pev(g_teacher, pev_origin, actor);
    CopyVec(actor, aim);
    aim[2] = 64.0;
    TestAimAt(g_spawn, aim);
    new rounds = cs_get_weapon_ammo(weapon);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    log_amx("BALDI_IMPACT damage=%.2f rounds=%d", g_teacherDamage, rounds - cs_get_weapon_ammo(weapon));
    TestCheck(cs_get_weapon_ammo(weapon) == rounds - 1 && g_teacherDamage > 0.0 && g_teacherDamage < 50.0 &&
        !g_teacherDown && !g_shotWeapon, "native_shot_hits_teacher_once_and_restores_collision");
    // 连射每一发都走引擎弹道。开下一枪前把准星压回去，别测成压枪水平。
    new Float:closeRange[3];
    CopyVec(actor, closeRange);
    closeRange[1] -= 56.0;
    TestAimAt(closeRange, aim);
    for (new i = 1; i < rounds && !g_teacherDown; i++) {
        set_pev(g_player, pev_punchangle, g_zero);
        ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    }
    log_amx("BALDI_IMPACT knockdown=%.2f rounds=%d", g_teacherDamage, rounds - cs_get_weapon_ammo(weapon));
    pev(g_art, pev_origin, pose);
    pev(g_art, pev_angles, angles);
    TestCheck(g_teacherDown && rounds - cs_get_weapon_ammo(weapon) >= 20 &&
        pev(g_teacher, pev_solid) == SOLID_NOT && pose[2] < 2.0 &&
        floatabs(angles[0] - 90.0) < 0.1, "one_magazine_floors_teacher_and_removes_collision");
    g_stunned = 0.0;
    entity_set_origin(g_player, actor);
    TeacherThink(g_teacher);
    pev(g_art, pev_origin, aim);
    TestCheck(g_state == STATE_PLAYING && get_distance_f(aim, pose) < 0.01,
        "downed_teacher_cannot_capture_or_resume_animation");
    StartRun(g_player);
    TestCheck(!g_teacherDown && g_teacherDamage == 0.0, "teacher_recovers_on_restart");
    cs_set_weapon_ammo(weapon, 30);
    // 出生点不动鼠标，准星正好压着上衣。以前测的是整张图的中心，打空气也能过。
    CopyVec(g_spawn, aim);
    aim[1] += 256.0;
    aim[2] += 27.0;
    TestAimAt(g_spawn, aim);
    new Float:eye[3], tutorTrace = create_tr2();
    CopyVec(g_spawn, eye);
    eye[2] += 27.0;
    SchoolShotBegin(weapon);
    engfunc(EngFunc_TraceLine, eye, aim, DONT_IGNORE_MONSTERS, g_player, tutorTrace);
    TestCheck(get_tr2(tutorTrace, TR_pHit) == g_tutor, "spawn_crosshair_hits_visible_tutor_shirt");
    eye[0] = aim[0] = g_flowTutorCenter[0] - 12.0;
    engfunc(EngFunc_TraceLine, eye, aim, DONT_IGNORE_MONSTERS, g_player, tutorTrace);
    TestCheck(get_tr2(tutorTrace, TR_pHit) != g_tutor, "tutor_clear_margin_does_not_stop_bullets");
    SchoolShotEnd(weapon);
    free_tr2(tutorTrace);
    CopyVec(g_flowTutorCenter, aim);
    aim[0] += 14.75;
    TestAimAt(g_spawn, aim);
    set_pev(g_player, pev_punchangle, g_zero);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    TestCheck(g_teacherDamage > 0.0 && pev(g_tutor, pev_solid) == SOLID_NOT,
        "opening_tutor_can_be_hit_without_blocking_walk");
    ExecuteHamB(Ham_TakeDamage, g_tutor, g_player, g_player, ACTOR_KO_DAMAGE, DMG_BULLET);
    ActivateSpoop();
    TestCheck(g_aggressive && g_teacherDown && pev(g_teacher, pev_solid) == SOLID_NOT,
        "early_knockdown_survives_story_activation");

    // 同一扇门前后各打一枪，区别只有手里多了一本书。
    StartRun(g_player);
    new gate = DoorIndex(find_ent_by_tname(0, "original_door_7395"));
    if (gate < 0) {
        TestCheck(false, "original_gate_for_native_shot");
        return;
    }
    new Float:spot[3] = { 0.0, -1504.0, 37.0 };
    TestAimAt(spot, g_originalDoorCenter[gate]);
    g_collected = 1;
    set_pev(g_player, pev_punchangle, g_zero);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    TestCheck(!g_doorBroken[gate], "one_book_native_shot_leaves_gate_intact");
    g_collected = 2;
    DoorApply(gate);
    set_pev(g_player, pev_punchangle, g_zero);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    TestCheck(g_doorBroken[gate] && !g_doorShotActive, "native_shot_breaks_unlocked_swing_door");
    StartRun(g_player);
    ActivateSpoop();
    g_npcsStarted = true;
    entity_set_origin(g_npc[NPC_PRINCIPAL], actor);
    entity_set_int(g_npcArt[NPC_PRINCIPAL], EV_INT_effects, 0);
    UpdateNpcArt(NPC_PRINCIPAL);
    CopyVec(actor, aim);
    aim[2] = 64.0;
    TestAimAt(closeRange, aim);
    set_pev(g_player, pev_punchangle, g_zero);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weapon);
    TestCheck(g_npcDamage[NPC_PRINCIPAL] == 30.0 && pev(g_npc[NPC_PRINCIPAL], pev_solid) == SOLID_NOT,
        "native_shot_hits_visible_principal_then_restores_walkthrough");
}

// 每组都重新开局，在这张地图上直接用道具、碰 NPC，免得上个用例留下的效果串场。
TestOriginalItemsAndNpcs()
{
    new Float:player[3], Float:now, effectSlot, itemsLeft;
    StartRun(g_player);
    g_itemSelected = 0;
    CollectOriginalItem(1);
    CmdPauseBaldi(g_player);
    CmdUseOriginalItem(g_player);
    TestCheck(g_items[0] == 1 && floatabs(g_stamina - 100.0) < 0.01, "paused_item_use_rejected");
    CmdResumeBaldi(g_player);
    CmdUseOriginalItem(g_player);
    TestCheck(g_items[0] == 0 && floatabs(g_stamina - 200.0) < 0.01,
        "zesty_bar_restores_double_stamina_and_is_consumed");

    CollectOriginalItem(10);
    CmdUseOriginalItem(g_player);
    TestCheck(g_items[0] == 0 && OriginalBootsActive(), "original_boots_activate_and_are_consumed");
    TestCheck(floatabs(g_bootsUntil - BaldiNow() - 15.0) < 0.1,
        "boots_original_fifteen_second_duration");

    StartRun(g_player);
    pev(g_player, pev_origin, player);
    StartRope(player);
    CollectOriginalItem(9);
    CmdUseOriginalItem(g_player);
    TestCheck(!g_rope && g_playDisappointed && floatabs(g_playCool - 15.0) < 0.01 && g_items[0] == 0,
        "scissors_cut_rope_and_disappoint_playtime");
    new model[128];
    pev(g_npcArt[NPC_PLAYTIME], pev_model, model, charsmax(model));
    TestCheck(bool:equal(model, "sprites/baldi_original/playtime_none.spr"),
        "playtime_disappointed_uses_original_sprite");

    StartRun(g_player);
    ActivateSpoop();
    pev(g_player, pev_origin, player);
    g_itemSelected = 0;
    CollectOriginalItem(7);
    CmdUseOriginalItem(g_player);
    effectSlot = -1;
    for (new i = 0; i < ITEM_EFFECTS; i++) if (g_itemEffect[i] > 0 && g_itemEffectType[i] == 7) {
        effectSlot = i;
        break;
    }
    TestCheck(effectSlot >= 0 && g_items[0] == 0,
        "alarm_item_creates_original_clock_and_is_consumed");
    if (effectSlot >= 0) {
        now = g_itemEffectStarted[effectSlot];
        ItemsTick(player, now + 29.9);
        TestCheck(!g_alarmRang[effectSlot], "alarm_does_not_ring_before_thirty_seconds");
        ItemsTick(player, now + 30.1);
        TestCheck(g_alarmRang[effectSlot] && floatabs(g_hearPriority - 8.0) < 0.01,
            "alarm_rings_at_thirty_seconds_with_original_priority_eight");
        ItemsTick(player, now + 35.1);
        TestCheck(g_itemEffect[effectSlot] == 0, "alarm_removed_after_thirty_five_seconds");
    }

    StartRun(g_player);
    pev(g_player, pev_origin, player);
    g_itemSelected = 0;
    CollectOriginalItem(4);
    CmdUseOriginalItem(g_player);
    effectSlot = -1;
    for (new i = 0; i < ITEM_EFFECTS; i++) if (g_itemEffect[i] > 0 && g_itemEffectType[i] == 4) {
        effectSlot = i;
        break;
    }
    TestCheck(effectSlot >= 0 && g_items[0] == 0, "bsoda_item_spawns_spray_and_is_consumed");
    TestCheck(g_guiltType == GUILT_DRINK && floatabs(g_guilt - 1.0) < 0.01,
        "bsoda_sets_original_drinking_rule");
    if (effectSlot >= 0) {
        new Float:before[3], Float:after[3];
        pev(g_itemEffect[effectSlot], pev_origin, before);
        now = g_itemEffectStarted[effectSlot];
        ItemsTick(player, now + TICK);
        pev(g_itemEffect[effectSlot], pev_origin, after);
        TestCheck(floatabs(get_distance_f(before, after) - 256.0 * TICK) < 0.05,
            "bsoda_moves_at_official_twenty_metres_per_second");
        ItemsTick(player, now + 30.1);
        TestCheck(g_itemEffect[effectSlot] == 0, "bsoda_removed_after_thirty_seconds");
    }

    StartRun(g_player);
    ActivateSpoop();
    pev(g_player, pev_origin, player);
    NpcsTick(player, BaldiNow());
    g_bullyWait = 0.0;
    BullyTick(player);
    TestCheck(g_bullyActive && pev(g_npc[NPC_BULLY], pev_solid) == SOLID_BBOX,
        "bully_activates_with_original_solid_wall");
    CollectOriginalItem(1);
    CollectOriginalItem(4);
    CollectOriginalItem(5);
    new Float:bully[3];
    pev(g_npc[NPC_BULLY], pev_origin, bully);
    BullyTick(bully);
    itemsLeft = 0;
    for (new i = 0; i < 3; i++)
        if (g_items[i]) itemsLeft++;
    TestCheck(itemsLeft == 2 && !g_bullyActive, "bully_takes_exactly_one_item_then_disappears");
    TestCheck(g_bullyWait >= 60.0 && g_bullyWait <= 120.0,
        "bully_original_sixty_to_one_twenty_respawn_wait");

    StartRun(g_player);
    ActivateSpoop();
    for (new i = 0; i < 6; i++) {
        DetainPlayer();
        new expected = g_detentionSeconds[i < 4 ? i : 4];
        TestCheck(floatabs(g_detention - float(expected)) < 0.01,
            "detention_escalates_15_30_45_60_99_99");
    }
    StartRun(g_player);
}

// 按玩家眼睛的位置瞄准，用 BSP 射线找目标，再发平时短按右键的那条命令。
TestAimAt(const Float:position[3], const Float:target[3])
{
    new Float:direction[3], Float:angles[3], Float:view[3] = { 0.0, 0.0, 27.0 };
    entity_set_origin(g_player, position);
    set_pev(g_player, pev_velocity, g_zero);
    set_pev(g_player, pev_view_ofs, view);
    for (new axis = 0; axis < 3; axis++)
        direction[axis] = target[axis] - position[axis] - view[axis];
    vector_to_angle(direction, angles);
    angles[0] = -angles[0];
    set_pev(g_player, pev_v_angle, angles);
    set_pev(g_player, pev_angles, angles);
}

TestEquipItem(item)
{
    for (new i = 0; i < 3; i++) g_items[i] = 0;
    g_itemSelected = 0;
    CollectOriginalItem(item);
}

bool:TestAimAtDoor(door)
{
    new axis = (g_originalDoorMaxs[door][0] - g_originalDoorMins[door][0] <
        g_originalDoorMaxs[door][1] - g_originalDoorMins[door][1]) ? 0 : 1;
    new Float:position[3], Float:target[3];
    CopyVec(g_originalDoorCenter[door], target);
    target[2] = 64.0;
    for (new sign = -1; sign <= 1; sign += 2) {
        CopyVec(target, position);
        position[axis] += float(sign) * 64.0;
        position[2] = 37.0;
        TestAimAt(position, target);
        if (DoorAimTarget(g_player, 128.0) == g_doorBody[door]) return true;
    }
    return false;
}

TestAimedOriginalItems()
{
    new Float:position[3], Float:target[3], label[96];
    StartRun(g_player);
    ActivateSpoop();
    // 原场景顺序是公用电话、录音机、汽水机、能量棒机、另一台汽水机。
    for (new object = 0; object < ORIGINAL_USE_OBJECTS; object++) {
        for (new axis = 0; axis < 3; axis++)
            target[axis] = (g_useObjectMin[object][axis] + g_useObjectMax[object][axis]) * 0.5;
        CopyVec(g_useObjectRoot[object], position);
        position[2] = 37.0;
        position[1] += object == 2 || object == 3 ? 72.0 : -72.0;
        TestAimAt(position, target);
        formatex(label, charsmax(label), "aim_hits_original_use_object_%d", object);
        TestCheck(FindOriginalUseObject(g_player) == object, label);
        TestEquipItem(object == 1 ? 6 : 5);
        g_antiHearUntil = 0.0;
        CmdUseOriginalItem(g_player);
        formatex(label, charsmax(label), "aimed_item_command_succeeds_at_object_%d", object);
        if (object == 0 || object == 1)
            TestCheck(g_items[0] == 0 && floatabs(g_antiHearUntil - BaldiNow() - 30.0) < 0.1, label);
        else TestCheck(g_items[0] == g_useObjectType[object], label);
        // 背对机器再试一次。路过售货机可不能自动扣钱，磁带也一样。
        target[1] = position[1] + (position[1] - target[1]);
        TestAimAt(position, target);
        TestEquipItem(object == 1 ? 6 : 5);
        CmdUseOriginalItem(g_player);
        formatex(label, charsmax(label), "wrong_aim_preserves_item_at_object_%d", object);
        TestCheck(g_items[0] == (object == 1 ? 6 : 5), label);
    }
    // 原版最远能隔十米交互。再退一米，就算瞄得准也得把硬币留下。
    CopyVec(g_useObjectRoot[2], position);
    position[1] += 11.0 * ORIGINAL_SCALE;
    position[2] = 37.0;
    CopyVec(g_useObjectRoot[2], target);
    TestAimAt(position, target);
    TestEquipItem(5);
    CmdUseOriginalItem(g_player);
    TestCheck(g_items[0] == 5, "quarter_cannot_buy_beyond_original_ten_metre_range");

    new yellow = -1, regular = -1;
    g_collected = 2;
    for (new door = 0; door < ORIGINAL_DOOR_COUNT; door++) {
        DoorApply(door);
        if (!TestAimAtDoor(door)) continue;
        if (g_originalDoorSwing[door]) yellow = door; else regular = door;
    }
    TestCheck(yellow >= 0 && regular >= 0,
        "item_tests_can_aim_at_original_yellow_and_ordinary_doors");
    if (yellow >= 0) {
        TestAimAtDoor(yellow);
        TestEquipItem(2);
        CmdUseOriginalItem(g_player);
        TestCheck(g_items[0] == 0 && DoorIsLocked(g_doorBody[yellow]) &&
            floatabs(g_doorLockUntil[yellow] - BaldiNow() - 15.0) < 0.1,
            "aimed_yellow_lock_consumed_and_locks_for_fifteen_seconds");
        TestEquipItem(3);
        CmdUseOriginalItem(g_player);
        TestCheck(g_items[0] == 3, "principal_key_does_not_unlock_yellow_door");
    }
    if (regular >= 0) {
        DoorLock(g_doorBody[regular], 15.0);
        TestAimAtDoor(regular);
        TestEquipItem(3);
        CmdUseOriginalItem(g_player);
        TestCheck(g_items[0] == 0 && !DoorIsLocked(g_doorBody[regular]) && g_doorShown[regular] == 1,
            "aimed_principal_key_consumed_unlocks_and_opens_door");
        TestEquipItem(8);
        CmdUseOriginalItem(g_player);
        TestCheck(g_items[0] == 0 && g_doorSilent[regular] == 4,
            "aimed_wd_nosquee_gives_four_silent_door_uses");
        TestEquipItem(2);
        CmdUseOriginalItem(g_player);
        TestCheck(g_items[0] == 2, "yellow_lock_does_not_consume_on_ordinary_door");
    }
    // 剪电线要对准 1st Prize 的碰撞箱，光靠得近还不够。
    StartRun(g_player);
    ActivateSpoop();
    g_npcsStarted = true;
    position[0] = 0.0;
    position[1] = -1000.0;
    position[2] = 37.0;
    target[0] = 0.0;
    target[1] = -920.0;
    target[2] = 37.0;
    entity_set_origin(g_npc[NPC_PRIZE], target);
    target[2] = 32.0;
    TestAimAt(position, target);
    TestEquipItem(9);
    CmdUseOriginalItem(g_player);
    TestCheck(g_items[0] == 0 && floatabs(g_prizeCrazy - 15.0) < 0.1,
        "aimed_scissors_disable_first_prize_for_fifteen_seconds");
    StartRun(g_player);
}

TestNpcPunishmentContacts()
{
    new Float:player[3] = { 0.0, -940.0, 37.0 };
    new Float:before[3] = { 0.0, -1000.0, 37.0 };
    new Float:after[3] = { 0.0, -880.0, 37.0 };
    new Float:measured[3], Float:now;
    StartRun(g_player);
    ActivateSpoop();
    entity_set_origin(g_player, player);
    TestCheck(NpcSweptPlayerContact(NPC_CRAFTERS, before, after, player),
        "crafters_swept_contact_catches_between_tick_endpoints");
    player[2] = 250.0;
    TestCheck(!NpcSweptPlayerContact(NPC_CRAFTERS, before, after, player),
        "swept_contact_rejects_player_outside_vertical_trigger");
    player[2] = 37.0;

    // 让校长自己走过来。碰上的这一帧就该送去留堂，晚一帧两人可能已经错开了。
    entity_set_origin(g_npc[NPC_PRINCIPAL], before);
    g_principalAngry = true;
    g_principalPause = 0.0;
    now = BaldiNow();
    g_npcRoute[NPC_PRINCIPAL] = now + 1.0;
    CopyVec(player, g_npcWaypoint[NPC_PRINCIPAL]);
    PrincipalTick(player, now);
    pev(g_player, pev_origin, measured);
    TestCheck(get_distance_f(measured, g_officePlayer) < 1.0 && g_detention > 14.0,
        "principal_moving_contact_teleports_player_and_starts_detention");

    StartRun(g_player);
    ActivateSpoop();
    player[1] = -940.0;
    entity_set_origin(g_player, player);
    entity_set_origin(g_npc[NPC_PLAYTIME], before);
    now = BaldiNow();
    g_npcRoute[NPC_PLAYTIME] = now + 1.0;
    CopyVec(player, g_npcWaypoint[NPC_PLAYTIME]);
    PlaytimeTick(player, now);
    TestCheck(g_rope && g_jumps == 0, "playtime_moving_contact_starts_five_jump_punishment");
    g_ropeWait = 0.0;
    g_ropePosition = 0.0;
    g_jumpHeight = 0.0;
    g_jumpVelocity = 0.0;
    g_jumps = 3;
    RopeTick(player);
    TestCheck(g_rope && g_jumps == 0 && floatabs(g_ropeWait - 2.0) < 0.01,
        "failed_rope_resets_all_progress_and_waits_two_seconds");
    for (new jump = 0; jump < 5; jump++) {
        g_ropeWait = 0.0;
        g_ropePosition = 0.0;
        g_jumpHeight = 1.0;
        g_jumpVelocity = 0.0;
        RopeTick(player);
    }
    TestCheck(!g_rope && g_jumps == 5 && g_playCool >= 14.9,
        "five_successful_rope_passes_release_player_with_cooldown");
    StartRope(player);
    after[1] = player[1] + ORIGINAL_SCALE + 0.1;
    after[0] = player[0];
    after[2] = player[2];
    RopeTick(after);
    TestCheck(!g_rope, "moving_one_original_metre_cancels_jump_rope");

    // 袜子冲得快，光看每帧的终点会错过接触。顺便查巴迪有没有一起传走。
    StartRun(g_player);
    ActivateSpoop();
    player[1] = -920.0;
    entity_set_origin(g_player, player);
    entity_set_origin(g_npc[NPC_CRAFTERS], before);
    g_craftersAngry = true;
    g_craftersSpeed = 3000.0;
    now = BaldiNow();
    g_npcRoute[NPC_CRAFTERS] = now + 1.0;
    CopyVec(player, g_npcWaypoint[NPC_CRAFTERS]);
    CraftersTick(player, now);
    pev(g_player, pev_origin, measured);
    TestCheck(g_craftersGone && floatabs(measured[1] + 1088.0) < 1.0,
        "fast_crafters_moving_contact_teleports_and_despawns");
    pev(g_teacher, pev_origin, measured);
    TestCheck(floatabs(measured[0]) < 1.0 && floatabs(measured[1] + 512.0) < 1.0,
        "crafters_teleports_baldi_to_original_interception_position");

    StartRun(g_player);
    ActivateSpoop();
    player[1] = -980.0;
    entity_set_origin(g_player, player);
    entity_set_origin(g_npc[NPC_PRIZE], player);
    g_prizeYaw = 90.0;
    set_pev(g_player, pev_velocity, g_zero);
    NpcPush(NPC_PRIZE, before, player, BaldiNow());
    pev(g_player, pev_velocity, measured);
    TestCheck(floatabs(measured[1] - (20.0 / TICK * 1.2 + 3.0 * ORIGINAL_SCALE / TICK)) < 0.1,
        "first_prize_hug_uses_original_front_anchor_and_velocity");
    g_bootsUntil = BaldiNow() + 15.0;
    set_pev(g_player, pev_velocity, g_zero);
    NpcPush(NPC_PRIZE, before, player, BaldiNow());
    pev(g_player, pev_velocity, measured);
    TestCheck(vector_length(measured) < 0.01, "boots_prevent_first_prize_hug_displacement");
    entity_set_origin(g_npc[NPC_SWEEP], player);
    NpcPush(NPC_SWEEP, before, player, BaldiNow());
    pev(g_player, pev_velocity, measured);
    TestCheck(vector_length(measured) < 0.01, "boots_prevent_gotta_sweep_displacement");
    g_bootsUntil = 0.0;
    NpcPush(NPC_SWEEP, before, player, BaldiNow());
    pev(g_player, pev_velocity, measured);
    TestCheck(floatabs(measured[1] - 20.0 / TICK) < 0.1,
        "gotta_sweep_contact_carries_player_at_sweep_velocity");

    StartRun(g_player);
    ActivateSpoop();
    g_bullyWait = 0.0;
    player[1] = -1100.0;
    entity_set_origin(g_player, player);
    BullyTick(player);
    entity_set_origin(g_npc[NPC_BULLY], before);
    after[1] = -900.0;
    new trace = create_tr2();
    engfunc(EngFunc_TraceHull, player, after, DONT_IGNORE_MONSTERS, HULL_HUMAN, g_player, trace);
    TestCheck(get_tr2(trace, TR_pHit) == g_npc[NPC_BULLY],
        "bully_physically_blocks_actual_player_hull_trace");
    free_tr2(trace);
    BullyTick(before);
    TestCheck(g_bullyActive && pev(g_npc[NPC_BULLY], pev_solid) == SOLID_BBOX,
        "bully_keeps_blocking_when_player_has_no_items");
    StartRun(g_player);
}
