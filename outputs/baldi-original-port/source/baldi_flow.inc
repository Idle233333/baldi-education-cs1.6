// Classic 1.4.3 的流程、界面消息和语音队列。原脚本对照 GameControllerScript、
// MathGameScript、NotebookScript、BaldiScript、EntranceScript 和 GameOverScript。
// 客户端用提取的原图画界面，武器继续走 CS。
#include "baldi_flow_audio.inc"
#define TASK_FLOW 700
#define FLOW_QUEUE 64

new g_msgBaldiUI, g_tutor, g_bookWrong, g_failedBooks;
new g_correctMask, g_wrongMask, g_mathA, g_mathB, g_mathOp, g_mathFeedback;
new bool:g_loadingMap, bool:g_feedHidden, bool:g_paused, bool:g_flowSuspended;
new Float:g_pauseAt, Float:g_pauseTotal, Float:g_mathDoneAt;
new Float:g_antiHearUntil, Float:g_hearPriority, Float:g_tutorStart;
new Float:g_bookRespawn[BOOKS], Float:g_flowNextHud, Float:g_endAt;
new bool:g_resultsStarted;
const Float:RESULTS_AUDIO_TAIL = 0.5;
new Float:g_finaleLoopAt, Float:g_endlessAngerAt, Float:g_endlessAngerRate;
new g_voiceQueue[FLOW_QUEUE], g_voiceRead, g_voiceCount;
new Float:g_voiceNext;
enum { LOSS_NONE, LOSS_FACE, LOSS_DEATH, LOSS_RARE, LOSS_RED, LOSS_MENU };
new g_lossPhase;
const Float:FACE_SECONDS = 1.2;
const Float:DEATH_SECONDS = 3.0;

// 答题和暂停时，BaldiNow 停表。语音、死亡镜头和换图照旧看 get_gametime。
Float:BaldiNow() { return (g_flowSuspended ? g_pauseAt : get_gametime()) - g_pauseTotal; }

bool:BaldiCanAct(id)
{
    return id == g_player && is_user_alive(id) && g_state == STATE_PLAYING && !g_paused && g_question < 0;
}

SuspendWorld()
{
    if (!g_flowSuspended) {
        g_pauseAt = get_gametime();
        g_flowSuspended = true;
    }
    if (g_player && is_user_alive(g_player)) {
        set_pev(g_player, pev_flags, pev(g_player, pev_flags) | FL_FROZEN);
        set_pev(g_player, pev_velocity, g_zero);
    }
}

ResumeWorld()
{
    if (g_flowSuspended) {
        g_pauseTotal += get_gametime() - g_pauseAt;
        g_flowSuspended = false;
    }
    if (g_player && is_user_alive(g_player)) set_pev(g_player, pev_flags, pev(g_player, pev_flags) & ~FL_FROZEN);
}

PrecacheFlow()
{
    for (new i = 0; i < sizeof g_ambientFiles; i++) precache_sound(g_ambientFiles[i]);
    precache_model("sprites/baldi_original/tutor_wave.spr");
    precache_model("sprites/baldi_original/tutor_talk.spr");
    for (new i = 0; i < FLOW_AUDIO_COUNT; i++) precache_sound(g_flowSound[i]);
}

InitFlow()
{
    g_msgBaldiUI = engfunc(EngFunc_RegUserMsg, "BaldiUI", -1);
    register_clcmd("baldi_answer", "CmdTypedAnswer");
    register_clcmd("baldi_pause", "CmdPauseBaldi");
    register_clcmd("baldi_resume", "CmdResumeBaldi");
    register_clcmd("baldi_menu", "CmdBaldiMenu");
    register_clcmd("baldi_results_ready", "CmdResultsReady");
    register_message(get_user_msgid("DeathMsg"), "CaptureNotice");
    register_forward(FM_CmdStart, "FlowCmdStart");
    set_task(TICK, "FlowFrame", TASK_FLOW, _, _, "b");
}

public FlowCmdStart(id, command, seed)
{
    if (id != g_player || BaldiCanAct(id)) return FMRES_IGNORED;
    set_uc(command, UC_Buttons, 0);
    set_uc(command, UC_ForwardMove, 0.0);
    set_uc(command, UC_SideMove, 0.0);
    set_uc(command, UC_UpMove, 0.0);
    return FMRES_HANDLED;
}

SendBaldiUI(const payload[])
{
    if (!g_msgBaldiUI || !g_player || !is_user_connected(g_player)) return;
    // BaldiUI 是直接找引擎 RegUserMsg 注册的，发消息也得走引擎的 MessageBegin。
    engfunc(EngFunc_MessageBegin, MSG_ONE, g_msgBaldiUI, g_zero, g_player);
    write_string(payload);
    message_end();
}

SendBaldiHud()
{
    new payload[128];
    formatex(payload, charsmax(payload), "H|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d", g_paused ? 4 : g_state,
        g_collected, clamp(floatround(g_stamina), 0, 200), g_itemSelected,
        g_items[0], g_items[1], g_items[2], g_exitCount, g_mode, g_finalExit);
    SendBaldiUI(payload);
    formatex(payload, charsmax(payload), "J|%d|%d|%d|%d|%d|%d|%d", g_rope, g_jumps,
        floatround(g_ropeWait * 1000.0), floatround(g_ropePosition * 1000.0),
        floatround(g_jumpHeight * 1000.0), floatround(g_detention),
        floatround(floatmax(0.0, g_bootsUntil - BaldiNow()) * 1000.0));
    SendBaldiUI(payload);
}

FlowVoice(sound)
{
    if (g_player && is_user_connected(g_player) && sound >= 0 && sound < FLOW_AUDIO_COUNT) {
        client_cmd(g_player, "spk ^"%s^"", g_flowSound[sound]);
        // 原版 MathGame 跟着 AudioSource 对口型。答题时世界暂停，老师还得把话说完。
        if (g_question >= 0 && !g_feedHidden && !g_bookWrong) {
            new payload[32];
            formatex(payload, charsmax(payload), "A|%d", floatround(g_flowSoundLength[sound] * 1000.0));
            SendBaldiUI(payload);
        }
    }
}

FlowMusic(sound, bool:loop = true)
{
    if (!g_player || !is_user_connected(g_player)) return;
    if (sound < 0) client_cmd(g_player, "mp3 stop");
    else client_cmd(g_player, "mp3 %s ^"sound/%s^"", loop ? "loopfile" : "playfile", g_flowSound[sound]);
}

ClearVoiceQueue()
{
    g_voiceRead = 0;
    g_voiceCount = 0;
    g_voiceNext = 0.0;
    SendBaldiUI("A|0");
    if (g_player && is_user_connected(g_player)) client_cmd(g_player, "stopsound");
}

QueueVoice(sound)
{
    if (g_voiceCount < FLOW_QUEUE) g_voiceQueue[g_voiceCount++] = sound;
}

ResetFlow()
{
    g_loadingMap = false;
    g_resultsStarted = false;
    ResetFinale();
    g_destination = SCENE_SCHOOL;
    g_flipped = false;
    SendBaldiUI("F|0");
    SendBaldiUI("B|0");
    g_flowSuspended = false;
    g_paused = false;
    g_pauseAt = 0.0;
    g_pauseTotal = 0.0;
    g_question = -1;
    g_mathDoneAt = 0.0;
    g_bookWrong = 0;
    g_failedBooks = 0;
    g_antiHearUntil = 0.0;
    g_hearPriority = 0.0;
    g_endAt = 0.0;
    g_finaleLoopAt = 0.0;
    g_lossPhase = LOSS_NONE;
    g_flowNextHud = 0.0;
    new mode[24];
    get_user_info(g_player, "baldi_mode", mode, charsmax(mode));
    g_mode = equal(mode, "endless") ? 1 : 0;
    g_endlessAngerAt = 0.0;
    g_endlessAngerRate = 0.01;
    for (new i = 0; i < BOOKS; i++) g_bookRespawn[i] = 120.0;
    for (new i = 0; i < EXITS; i++) DoorsSetEntrance(g_flowEntranceIds[i], true);
    ClearVoiceQueue();
    SendBaldiUI("C");
    SendBaldiUI("P|0");
    ResetDoors();
}

SpawnTutor()
{
    g_tutor = create_entity("info_target");
    if (!g_tutor) return;
    entity_set_string(g_tutor, EV_SZ_classname, "baldi_original_tutor");
    entity_set_model(g_tutor, "sprites/baldi_original/tutor_wave.spr");
    new Float:mins[3] = { -16.0, -16.0, -49.0 }, Float:maxs[3] = { 16.0, 16.0, 49.0 };
    entity_set_size(g_tutor, mins, maxs);
    set_pev(g_tutor, pev_takedamage, DAMAGE_AIM);
    set_pev(g_tutor, pev_health, 100000.0);
    entity_set_origin(g_tutor, g_flowTutorCenter);
    entity_set_int(g_tutor, EV_INT_solid, SOLID_NOT);
    entity_set_int(g_tutor, EV_INT_movetype, MOVETYPE_NONE);
    entity_set_int(g_tutor, EV_INT_rendermode, kRenderTransAlpha);
    entity_set_float(g_tutor, EV_FL_renderamt, 255.0);
    entity_set_float(g_tutor, EV_FL_scale, g_flowTutorScale);
    g_tutorStart = BaldiNow();
    FlowMusic(FA_SCHOOL);
    FlowVoice(FA_HI);
}

ClearFlowEntities()
{
    if (g_tutor > 0 && is_valid_ent(g_tutor)) remove_entity(g_tutor);
    g_tutor = 0;
}

ActivateSpoop()
{
    if (g_aggressive) return;
    g_aggressive = true;
    g_nextSlap = BaldiNow() + 3.0;
    g_endlessAngerAt = BaldiNow();
    if (is_valid_ent(g_tutor)) entity_set_int(g_tutor, EV_INT_effects, EF_NODRAW);
    if (!g_teacherDown) {
        entity_set_int(g_art, EV_INT_effects, 0);
        NpcSetSolid(g_teacher, SOLID_NOT);
    }
    for (new i = 0; i < EXITS; i++) DoorsSetEntrance(g_flowEntranceIds[i], false);
    ClearVoiceQueue();
    FlowMusic(FA_HANG, false);
}

BaldiHear(const Float:origin[3], Float:priority)
{
    if (g_teacherDown) return;
    if (BaldiNow() < g_antiHearUntil || priority < g_hearPriority) return;
    CopyVec(origin, g_lastKnown);
    g_lastKnown[2] = 37.0;
    g_hearPriority = priority;
    g_nextRoute = 0.0;
}

BaldiAntiHear(Float:seconds)
{
    g_antiHearUntil = BaldiNow() + seconds;
    g_hearPriority = 0.0;
    CopyVec(g_allTargets[random_num(0, ALL_TARGETS - 1)], g_lastKnown);
    g_nextRoute = 0.0;
}

DoorNoise(const Float:origin[3], Float:priority) { BaldiHear(origin, priority); }

HearPlayer()
{
    if (!g_player || !is_user_alive(g_player)) return;
    new Float:origin[3];
    pev(g_player, pev_origin, origin);
    BaldiHear(origin, 3.0);
}

SpawnBook(i)
{
    new bookEntity = create_entity("info_target");
    if (!bookEntity) return;
    g_books[i] = bookEntity;
    entity_set_string(bookEntity, EV_SZ_classname, BOOK_CLASS);
    entity_set_model(bookEntity, g_bookModels[i]);
    entity_set_origin(bookEntity, g_bookPos[i]);
    entity_set_int(bookEntity, EV_INT_solid, SOLID_NOT);
    entity_set_int(bookEntity, EV_INT_movetype, MOVETYPE_NONE);
    entity_set_float(bookEntity, EV_FL_scale, g_bookScale[i]);
    entity_set_int(bookEntity, EV_INT_rendermode, kRenderTransAlpha);
    entity_set_float(bookEntity, EV_FL_renderamt, 255.0);
}

bool:TryNotebook(id, bool:aimed)
{
    new Float:origin[3], Float:eye[3], Float:offset[3], Float:angles[3], Float:viewForward[3];
    pev(id, pev_origin, origin);
    pev(id, pev_view_ofs, offset);
    pev(id, pev_v_angle, angles);
    for (new k = 0; k < 3; k++) eye[k] = origin[k] + offset[k];
    engfunc(EngFunc_MakeVectors, angles);
    global_get(glb_v_forward, viewForward);
    for (new i = 0; i < BOOKS; i++) {
        if (g_taken[i] || !is_valid_ent(g_books[i])) continue;
        if (get_distance_f(eye, g_bookPos[i]) > 128.0 || !ClearSight(eye, g_bookPos[i])) continue;
        if (aimed) {
            new Float:delta[3], Float:distance, Float:alongView;
            for (new k = 0; k < 3; k++) delta[k] = g_bookPos[i][k] - eye[k];
            distance = vector_length(delta);
            for (new k = 0; k < 3; k++) alongView += delta[k] * viewForward[k];
            if (distance > 1.0 && alongView / distance < 0.94) continue;
        }
        BeginNotebook(id, i);
        return true;
    }
    return false;
}

BeginNotebook(id, book)
{
    if (!BaldiCanAct(id) || g_taken[book]) return;
    CloseSchoolBuy();
    g_question = book;
    g_problem = 0;
    g_bookWrong = 0;
    g_correctMask = 0;
    g_wrongMask = 0;
    g_feedHidden = g_aggressive;
    g_taken[book] = true;
    g_collected++;
    // 拿起最后一本就抬起门厅，别等交卷才动。
    BeginFinale();
    g_bookRespawn[book] = 120.0;
    if (is_valid_ent(g_books[book])) remove_entity(g_books[book]);
    g_books[book] = 0;
    SuspendWorld();
    ClearVoiceQueue();
    if (!g_aggressive) FlowMusic(FA_LEARN);
    if (g_collected == 1) {
        QueueVoice(FA_MATH_INTRO);
        QueueVoice(FA_HOWTO);
    }
    AskProblem(id);
    SendBaldiHud();
}

SendMath()
{
    new payload[128];
    formatex(payload, charsmax(payload), "M|%d|%d|%d|%d|%d|%d|%d|%d", g_problem + 1, g_mathA, g_mathB,
        g_mathOp, g_correctMask, g_wrongMask, g_feedHidden ? 2 : (g_bookWrong ? 1 : 0), g_mathFeedback);
    SendBaldiUI(payload);
}

AskProblem(id)
{
    if (id != g_player) return;
    g_mathFeedback = 0;
    g_mathA = floatround(random_float(0.0, 9.0));
    g_mathB = floatround(random_float(0.0, 9.0));
    g_mathOp = floatround(random_float(0.0, 1.0));
    // 第三题出乱码。故事模式从第二本开始每本都有，无尽模式只坑你第二本。
    if (g_problem == 2 && ((!g_mode && g_collected > 1) || (g_mode && g_collected == 2))) g_mathOp = 2;
    g_correct = g_mathOp == 1 ? g_mathA - g_mathB : g_mathA + g_mathB;
    if (!g_aggressive) {
        QueueVoice(FA_PROBLEM1 + g_problem);
        QueueVoice(g_mathOp == 2 ? FA_SCREECH : FA_NUMBER0 + g_mathA);
        QueueVoice(g_mathOp == 1 ? FA_MINUS : FA_PLUS);
        QueueVoice(g_mathOp == 2 ? FA_SCREECH : FA_NUMBER0 + g_mathB);
        QueueVoice(FA_EQUALS);
    }
    SendMath();
}

public CmdTypedAnswer(id)
{
    if (id != g_player || g_state != STATE_PLAYING || g_question < 0 || g_problem >= 3 || g_paused)
        return PLUGIN_HANDLED;
    new answer[64];
    read_args(answer, charsmax(answer));
    remove_quotes(answer);
    trim(answer);
    return SubmitTypedAnswer(id, answer);
}

SubmitTypedAnswer(id, const answer[])
{
    if (id != g_player || g_state != STATE_PLAYING || g_question < 0 || g_problem >= 3 || g_paused)
        return PLUGIN_HANDLED;
    if (g_destination) return PLUGIN_HANDLED;
    // 先认彩蛋码，再按原题判分。输对暗号照样可能吃个叉。
    if (equal(answer, "31718")) {
        g_destination = SCENE_TESTROOM;
        g_endAt = get_gametime() + 1.2;
        SendBaldiUI("T|1");
    } else if (equal(answer, "53045009")) {
        g_flipped = true;
        SendBaldiUI("F|1");
        SendBaldiUI("T|2");
    }
    new expected[32];
    num_to_str(g_correct, expected, charsmax(expected));
    ClearVoiceQueue();
    if (g_mathOp != 2 && equal(answer, expected)) {
        g_correctMask |= (1 << g_problem);
        if (!g_aggressive) QueueVoice(FA_PRAISE1 + random_num(0, 4));
    } else {
        g_wrongMask |= (1 << g_problem);
        g_bookWrong++;
        g_mistakes++;
        ActivateSpoop();
        if (g_mode || g_problem == 2) g_anger = floatmax(0.5, g_anger + 1.0);
        else g_tempAnger += 0.25;
    }
    g_problem++;
    if (g_problem < 3) AskProblem(id);
    else {
        if (!g_aggressive) g_mathFeedback = 1;
        else if (g_mode && g_bookWrong == 0) g_mathFeedback = 5;
        else if (!g_mode && g_bookWrong == 3) {
            g_mathFeedback = 4;
            g_failedBooks++;
            new Float:origin[3];
            pev(id, pev_origin, origin);
            BaldiHear(origin, 7.0);
        } else g_mathFeedback = random_num(2, 3);
        g_mathDoneAt = get_gametime() + 5.0;
        SendMath();
    }
    return PLUGIN_HANDLED;
}

FinishNotebook()
{
    if (g_question < 0) return;
    g_question = -1;
    g_mathDoneAt = 0.0;
    ClearVoiceQueue();
    SendBaldiUI("C");
    ResumeWorld();
    if (g_stamina < 100.0) g_stamina = 100.0;
    if (g_collected == 1 && !g_aggressive) {
        AwardOriginalQuarter();
        FlowVoice(FA_PRIZE);
    }
    if (g_mode && g_bookWrong == 0) g_anger = floatmax(0.5, g_anger - 1.0);
    if (!g_mode && g_collected == BOOKS) {
        FlowVoice(FA_ALL);
    }
    if (!g_aggressive) FlowMusic(FA_SCHOOL);
    SendBaldiHud();
}

CloseQuestion()
{
    g_question = -1;
    g_mathDoneAt = 0.0;
    ClearVoiceQueue();
    SendBaldiUI("C");
    if (!g_paused) ResumeWorld();
}

bool:FlowInside(const Float:point[3], const Float:mins[3], const Float:maxs[3])
{
    for (new k = 0; k < 3; k++)
        if (point[k] < mins[k] || point[k] > maxs[k]) return false;
    return true;
}

// 门口的触发区很薄，站着和蹲着都要按玩家当下的碰撞箱算。
bool:PlayerTouchesExit(const Float:pos[3], exitIndex)
{
    new Float:mins[3], Float:maxs[3];
    pev(g_player, pev_mins, mins);
    pev(g_player, pev_maxs, maxs);
    for (new k = 0; k < 3; k++) {
        if (pos[k] + maxs[k] < g_flowExitMins[exitIndex][k] ||
            pos[k] + mins[k] > g_flowExitMaxs[exitIndex][k]) return false;
    }
    return true;
}

CheckExits(const Float:player[3], Float:now)
{
    if (!g_finale || g_mode || g_collected < BOOKS || !BaldiCanAct(g_player)) return;
    // 四个出口谁都能当真门，先碰到的三个先封上。
    for (new i = 0; i < EXITS; i++) {
        if (!g_exitReached[i] && g_exitCount < 3 && TouchesFoyer(player, i)) {
            g_exitReached[i] = true;
            g_exitCount++;
            DoorsSetEntrance(g_flowEntranceIds[i], false, true);
            BaldiHear(player, 8.0);
            switch (g_exitCount) {
                case 1: {
                    FlowVoice(FA_SWITCH);
                    FlowMusic(FA_MACHINE_QUIET);
                    // 原版撞上第一扇假出口才亮红灯，拿齐七本时先别急着变色。
                    message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, g_player);
                    write_short(1 << 10);
                    write_short(0);
                    write_short(4);
                    write_byte(255);
                    write_byte(0);
                    write_byte(0);
                    write_byte(65);
                    message_end();
                }
                case 2: FlowMusic(FA_MACHINE_START);
                case 3: {
                    FlowMusic(FA_MACHINE_REV, false);
                    g_finaleLoopAt = now + g_flowSoundLength[FA_MACHINE_REV];
                    for (new last = 0; last < EXITS; last++)
                        if (!g_exitReached[last]) g_finalExit = last;
                }
            }
            log_amx("BALDI_ESCAPE sealed=%s count=%d last=%d", g_exitSide[i], g_exitCount, g_finalExit);
            SendBaldiHud();
            return;
        }
        if (g_finalExit == i && g_exitCount == 3) {
            OpenLastExit(player, i);
            if (g_openExit == i && (PlayerTouchesExit(player, i) || CrossedLastExit(player, i))) {
                WinRun();
                return;
            }
        }
    }
}

public CaptureNotice(msg, dest, receiver)
{
    // 脚本触发的死亡在 CS 里叫 world。原 HUD 没有 d_world，借 d_skull 显示骷髅。
    if (g_state == STATE_LOST && g_lossPhase == LOSS_DEATH && get_msg_arg_int(2) == g_player)
        set_msg_arg_string(4, "skull");
    return PLUGIN_CONTINUE;
}

LoseRun(id)
{
    if (id != g_player || g_state != STATE_PLAYING) return;
    CloseQuestion();
    StopRope();
    g_paused = false;
    g_state = STATE_LOST;
    SuspendWorld();
    FlowMusic(-1);
    SendBaldiUI("P|0");
    SendBaldiHud();
    if (is_user_alive(id)) {
        g_lossPhase = LOSS_FACE;
        g_endAt = get_gametime() + FACE_SECONDS;
        SendBaldiUI("L|1");
        FlowVoice(FA_SCREECH);
        log_amx("BALDI_CAPTURE face time=%.3f", get_gametime());
    } else BeginNativeDeath(id);
}

BeginNativeDeath(id)
{
    // 学校继续暂停，放开玩家让 CS 播死亡动作和镜头。
    // 先记下 LOSS_DEATH，再调 Ham_Killed，它会立刻回调 PlayerKilled。
    g_lossPhase = LOSS_DEATH;
    g_endAt = get_gametime() + DEATH_SECONDS;
    SendBaldiUI("L|2");
    if (is_user_alive(id)) {
        set_pev(id, pev_flags, pev(id, pev_flags) & ~FL_FROZEN);
        set_pev(id, pev_health, 0.0);
        ExecuteHamB(Ham_Killed, id, id, GIB_NEVER);
    }
    log_amx("BALDI_CAPTURE death time=%.3f deadflag=%d sequence=%d",
        get_gametime(), pev(id, pev_deadflag), pev(id, pev_sequence));
}

WinRun()
{
    if (g_state != STATE_PLAYING) return;
    new Float:runSeconds = BaldiNow() - g_started;
    CloseSchoolBuy();
    CloseQuestion();
    StopRope();
    g_state = STATE_WON;
    SuspendWorld();
    FlowMusic(-1);
    g_finaleLoopAt = 0.0;
    g_flipped = false;
    SendBaldiUI("F|0");
    message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, g_player);
    write_short(1);
    write_short(0);
    write_short(0);
    write_byte(0);
    write_byte(0);
    write_byte(0);
    write_byte(0);
    message_end();
    log_amx("BALDI_ESCAPE finish=%s failedBooks=%d", g_exitSide[g_finalExit], g_failedBooks);
    if (g_failedBooks == BOOKS) {
        g_destination = SCENE_SECRET;
        g_endAt = get_gametime() + 0.25;
        return;
    }
    // 等客户端把通关图画出来再放语音。老客户端不会回消息，最多等五秒。
    // 这五秒只管等开场，不能拿来掐掉台词的后半句。
    g_resultsStarted = false;
    g_endAt = get_gametime() + 5.0;
    new payload[96];
    formatex(payload, charsmax(payload), "W|0|%d|%d", g_collected, floatround(runSeconds));
    SendBaldiUI(payload);
    SendBaldiHud();
}

bool:StoryResults()
{
    return !g_scene && !g_destination && g_state == STATE_WON && !g_mode &&
        g_collected == BOOKS && g_failedBooks < BOOKS;
}

StartResultsAudio(bool:drawn)
{
    if (!StoryResults() || g_resultsStarted) return;
    g_resultsStarted = true;
    // 用 play2 一口气放完整段 WAV，免得 VOX 按句子拆。
    client_cmd(g_player, "play2 ^"%s^"", g_flowSound[FA_WIN]);
    new Float:now = get_gametime();
    // 采样数换出来的时长是秒。Pawn 用枚举查 const 数组有时会丢掉 Float 标签，
    // 这里要显式转回浮点再相加，否则结尾那句又说不完了。
    new Float:duration = Float:g_flowSoundLength[FA_WIN];
    g_endAt = floatadd(now, floatadd(duration, RESULTS_AUDIO_TAIL));
    log_amx("BALDI_RESULTS start=%.3f drawn=%d wav=%s duration=%.6f until=%.3f",
        now, drawn, g_flowSound[FA_WIN], g_flowSoundLength[FA_WIN], g_endAt);
}

public CmdResultsReady(id)
{
    if (id == g_player) StartResultsAudio(true);
    return PLUGIN_HANDLED;
}

ResultsTick(Float:now)
{
    if (!StoryResults() || now < g_endAt) return;
    if (!g_resultsStarted) {
        StartResultsAudio(false);
        return;
    }
    g_endAt = INF;
    // 只有单机房主自己退出。专用服不关，也不往别人的客户端发 quit。
    if (is_dedicated_server()) return;
    log_amx("BALDI_RESULTS quit=%.3f", now);
    server_cmd("quit");
}

public CmdPauseBaldi(id)
{
    if (id != g_player || g_state != STATE_PLAYING || g_question >= 0 || g_paused) return PLUGIN_HANDLED;
    g_paused = true;
    SuspendWorld();
    SendBaldiUI("P|1");
    SendBaldiHud();
    return PLUGIN_HANDLED;
}

public CmdResumeBaldi(id)
{
    if (id != g_player || !g_paused) return PLUGIN_HANDLED;
    g_paused = false;
    ResumeWorld();
    SendBaldiUI("P|0");
    SendBaldiHud();
    return PLUGIN_HANDLED;
}

public CmdBaldiMenu(id)
{
    if (id != g_player || !is_user_connected(id) || StoryResults()) return PLUGIN_HANDLED;
    FlowMusic(-1);
    ClearVoiceQueue();
    SendBaldiUI("C");
    SendBaldiUI("P|0");
    g_destination = SCENE_SCHOOL;
    g_endAt = INF;
    SendBaldiUI("F|0");
    SendBaldiUI("B|0");
    client_cmd(id, "disconnect");
    return PLUGIN_HANDLED;
}

public FlowFrame()
{
    if (!g_enabled || !g_player || !is_user_connected(g_player)) return;
    new Float:realNow = get_gametime(), Float:now = BaldiNow();
    if (g_scene) {
        BonusTick();
        return;
    }
    SchoolBuyTick();
    if (g_destination) {
        if (realNow >= g_endAt) {
            new map[32];
            copy(map, charsmax(map), g_destination == SCENE_SECRET ? "baldi_secret" : "baldi_testroom");
            g_endAt = INF;
            if (!is_map_valid(map)) {
                log_amx("BALDI_BONUS invalid map %s", map);
                CmdBaldiMenu(g_player);
                return;
            }
            // Xash 读下一张 BSP 时会停画面。趁还能画，先把 LOAD 送上屏。
            if (!g_loadingMap) {
                g_loadingMap = true;
                FlowMusic(-1);
                ClearVoiceQueue();
                SendBaldiUI("D|1");
                g_endAt = realNow + 0.2;
                return;
            }
            log_amx("BALDI_BONUS transfer=%s", map);
            engine_changelevel(map);
        }
        return;
    }
    if (g_state == STATE_WON) {
        ResultsTick(realNow);
        return;
    }

    if (g_voiceRead < g_voiceCount && realNow >= g_voiceNext && !g_paused) {
        new sound = g_voiceQueue[g_voiceRead++];
        FlowVoice(sound);
        g_voiceNext = realNow + g_flowSoundLength[sound];
    }
    if (realNow >= g_flowNextHud) {
        SendBaldiHud();
        g_flowNextHud = realNow + 0.2;
    }
    if (g_state == STATE_LOST && realNow >= g_endAt) {
        if (g_lossPhase == LOSS_FACE) BeginNativeDeath(g_player);
        else if (g_lossPhase == LOSS_DEATH && (g_testRare || random_float(1.0, 99.0) >= 98.0)) {
            g_lossPhase = LOSS_RARE;
            g_endAt = realNow + 5.0;
            SendBaldiUI("L|3");
            log_amx("BALDI_CAPTURE rare time=%.3f", realNow);
        } else if (g_lossPhase == LOSS_RARE) {
            g_lossPhase = LOSS_RED;
            g_endAt = realNow + 5.0;
            SendBaldiUI("L|4");
            FlowVoice(FA_LOSE);
            log_amx("BALDI_CAPTURE red time=%.3f", realNow);
        } else if (g_lossPhase == LOSS_DEATH || g_lossPhase == LOSS_RED) {
            g_lossPhase = LOSS_MENU;
            log_amx("BALDI_CAPTURE menu time=%.3f", realNow);
            FinishCaptureSelftest();
            CmdBaldiMenu(g_player);
        }
        return;
    }

    if (g_state != STATE_PLAYING || g_paused) return;
    if (g_question >= 0) {
        if (g_problem == 3 && realNow >= g_mathDoneAt) FinishNotebook();
        return;
    }
    if (!g_aggressive && !g_teacherDown && is_valid_ent(g_tutor)) {
        new Float:elapsed = floatmax(0.0, now - g_tutorStart);
        entity_set_float(g_tutor, EV_FL_frame,
            elapsed < 3.333333 ? float(floatround(elapsed * 7.5, floatround_floor)) : 0.0);
    }
    if (g_finaleLoopAt > 0.0 && now >= g_finaleLoopAt) {
        FlowMusic(FA_MACHINE_LOOP);
        g_finaleLoopAt = 0.0;
    }

    // 无尽模式得离开书桌够远，刷新倒计时才往下走。
    if (g_mode && is_user_alive(g_player)) {
        new Float:origin[3];
        pev(g_player, pev_origin, origin);
        for (new i = 0; i < BOOKS; i++)
            if (g_taken[i] && get_distance_f(origin, g_bookPos[i]) > 60.0 * ORIGINAL_SCALE) {
                g_bookRespawn[i] -= TICK;
                if (g_bookRespawn[i] <= 0.0) {
                    g_taken[i] = false;
                    SpawnBook(i);
                }
            }
        if (g_aggressive && now >= g_endlessAngerAt) {
            g_anger = floatmax(0.5, g_anger + g_endlessAngerRate);
            g_endlessAngerRate += 0.00025;
            g_endlessAngerAt = now + 1.0;
        }
    }
}
