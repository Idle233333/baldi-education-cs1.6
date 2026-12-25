// 四个出口轮流当最后一扇。每轮都真交卷、查 BSP 碰撞，再让玩家走出校门。
new g_testExit = -1;
new bool:g_testResultsOnly;

TestRealExitHulls()
{
    g_testExit = 0;
    set_task(0.35, "TestExitApproach", 761);
}

TestFinishBooks(bool:allWrong)
{
    for (new book = 0; book < BOOKS; book++) {
        BeginNotebook(g_player, book);
        if (book == BOOKS - 1)
            TestCheck(g_finale && g_question == book && g_flowSuspended,
                "last_pickup_raises_foyers_during_quiz");
        for (new q = 0; q < 3; q++) {
            if (book == 0 && q == 0 && !allWrong && g_testExit == 0)
                SubmitTypedAnswer(g_player, "53045009");
            else TestAnswer(!allWrong);
        }
        FinishNotebook();
    }
}

TestSealThree(last)
{
    new Float:pos[3];
    for (new j = 1; j <= 3; j++) {
        new foyer = (last + j) % EXITS;
        CopyVec(g_exitPos[foyer], pos);
        pos[g_entranceAxis[foyer]] -= 205.0 * g_exitDir[foyer];
        // 原地连判两次，同一扇门也只能记一次。
        CheckExits(pos, BaldiNow());
        CheckExits(pos, BaldiNow());
        TestCheck(!FlowInside(pos, g_flowNearExitMins[foyer], g_flowNearExitMaxs[foyer]) &&
            g_exitCount == j && g_exitReached[foyer] && pev(g_entrancePanel[foyer][1], pev_solid) == SOLID_BSP &&
            pev(g_outerDoor[foyer], pev_solid) == SOLID_BSP, "foyer_hull_overlap_seals_only_once");
    }
    TestCheck(g_finalExit == last && g_openExit == -1 && !g_exitReached[last],
        "only_remaining_exit_selected");
}

public TestExitApproach()
{
    if (!g_testRunning || !is_user_alive(g_player)) return;
    StartRun(g_player);
    g_mode = 0;
    new lastExit = g_testExit, axis = g_entranceAxis[lastExit], Float:from[3], Float:nearDoor[3], Float:threshold[3];
    CopyVec(g_exitPos[lastExit], from);
    from[axis] -= 229.0 * g_exitDir[lastExit];
    CopyVec(g_exitPos[lastExit], nearDoor);
    nearDoor[axis] -= 90.0 * g_exitDir[lastExit];
    CopyVec(g_exitPos[lastExit], threshold);
    threshold[axis] -= 18.0 * g_exitDir[lastExit];
    TestCheck(!g_flipped && g_openExit < 0 && pev(g_outerDoor[lastExit], pev_solid) == SOLID_BSP,
        "fresh_run_resets_orientation_and_exterior");
    CheckExits(nearDoor, BaldiNow());
    TestCheck(!g_exitCount && !g_finale, "no_escape_before_seven_books");
    TestFinishBooks(false);
    if (lastExit == 0) TestCheck(g_flipped && g_mistakes == 7,
    "fliparoo_survives_quiz_and_counts_wrong");
    TestSealThree(lastExit);
    new routeTrace = create_tr2(), Float:fraction;
    engfunc(EngFunc_TraceHull, from, nearDoor, IGNORE_MONSTERS, HULL_HUMAN, g_player, routeTrace);
    get_tr2(routeTrace, TR_flFraction, fraction);
    TestCheck(fraction >= 0.999 && !get_tr2(routeTrace, TR_StartSolid),
        "raised_foyer_passes_real_player_hull");
    engfunc(EngFunc_TraceHull, nearDoor, g_exitPos[lastExit], IGNORE_MONSTERS, HULL_HUMAN, g_player, routeTrace);
    TestCheck(get_tr2(routeTrace, TR_pHit) == g_outerDoor[lastExit],
        "closed_exterior_is_actual_blocker");
    CheckExits(nearDoor, BaldiNow());
    TestCheck(g_openExit == lastExit && pev(g_outerDoor[lastExit], pev_solid) == SOLID_NOT &&
        !(pev(g_outerOpenArt[lastExit], pev_effects) & EF_NODRAW) && g_state == STATE_PLAYING,
        "final_door_opens_before_winning");
    engfunc(EngFunc_TraceHull, nearDoor, threshold, IGNORE_MONSTERS, HULL_HUMAN, g_player, routeTrace);
    get_tr2(routeTrace, TR_flFraction, fraction);
    TestCheck(fraction >= 0.999 && !get_tr2(routeTrace, TR_StartSolid),
        "outer_door_clear_at_win_trigger");
    free_tr2(routeTrace);
    // 刚才为了测碰撞开过门。先合上，再看玩家走近时它会不会自己开。
    SetExterior(lastExit, false);
    g_openExit = -1;
    entity_set_origin(g_player, from);
    g_testWalking = true;
    set_task(1.9, "TestExitWalked", 762);
}

public TestExitWalked()
{
    if (!g_testRunning) return;
    g_testWalking = false;
    new lastExit = g_testExit, Float:pos[3];
    pev(g_player, pev_origin, pos);
    log_amx("BALDI_EXIT_HULL exit=%d open=%d state=%d position=%.2f,%.2f,%.2f",
        lastExit, g_openExit, g_state, pos[0], pos[1], pos[2]);
    TestCheck(g_state == STATE_WON && g_flowSuspended && g_openExit == lastExit &&
        (PlayerTouchesExit(pos, lastExit) || CrossedLastExit(pos, lastExit)),
        "final_exit_wins_at_actual_hull_contact");
    if (g_testResultsOnly) {
        // 单测结局时让它自己播完、自己退出，别急着开下一局。
        TestCheck(StoryResults() && g_collected == 7 && g_exitCount == 3,
            "normal_seven_book_results");
        new Float:deadline = g_endAt;
        TestCheck(g_resultsStarted && deadline - get_gametime() > 7.0 && deadline - get_gametime() <= 10.6,
            "results_audio_uses_seconds_and_is_in_progress");
        CmdRestart(g_player);
        CmdPauseBaldi(g_player);
        CmdBaldiMenu(g_player);
        TestCheck(StoryResults() && !g_paused && g_endAt == deadline,
            "results_not_skipped_by_game_controls");
        log_amx("BALDI_RESULTS checks=%d failures=%d", g_testChecks, g_testFailures);
        return;
    }
    if (++g_testExit < EXITS) {
        set_task(0.2, "TestExitApproach", 761);
        return;
    }
    g_testExit = -1;
    StartRun(g_player);
    TestCheck(BaldiCanAct(g_player) && !g_flowSuspended && !g_exitCount && !g_collected && !g_finale &&
        !g_flipped && g_finalExit == -1 && g_openExit == -1,
        "final_exit_test_restores_playable_run");
    StartBullyWalkTest();
}

#include "baldi_bonus_tests.inc"
