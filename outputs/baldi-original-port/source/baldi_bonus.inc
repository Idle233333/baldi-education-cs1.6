// level5 和 level6 各跑各的 BSP 和角色。切进彩蛋房就停学校时钟，
// 不刷本子，也不用担心校长追进来查岗。
#include "baldi_bonus_scene.inc"
#define BONUS_FACE "sprites/baldi_original/bonus/placeface.spr"
#define BONUS_AUDIO "baldi_original/npc/test.wav"
#define TASK_BONUS_READY 728
new g_bonusDoor, g_bonusOpenArt, g_bonusFace[2];
new bool:g_bonusPlayed;
new Float:g_bonusCloseAt, Float:g_bonusEndAt;
new Float:g_bonusGoal[3], Float:g_bonusSpeed, Float:g_bonusWanderAt, Float:g_bonusAudioUntil;

BonusPrecache()
{
    if (g_scene == SCENE_SECRET) {
        precache_sound(g_doorSounds[0]);
        precache_sound(g_doorSounds[1]);
        precache_sound(g_flowSound[FA_SECRET]);
    } else {
        precache_model(BONUS_FACE);
        precache_sound(BONUS_AUDIO);
    }
}

InitBonus()
{
    if (g_scene == SCENE_SECRET) {
        g_bonusDoor = find_ent_by_tname(0, "bonus_secret_door");
        g_bonusOpenArt = find_ent_by_tname(0, "bonus_secret_door_open");
        if (!g_bonusDoor || !g_bonusOpenArt || !find_ent_by_tname(0, "bonus_filename")
            || !find_ent_by_tname(0, "bonus_banana") || !find_ent_by_tname(0, "bonus_baldi")) {
            set_fail_state("Incomplete level5 door or sprite entities");
            return;
        }
        new Float:banana[3];
        pev(find_ent_by_tname(0, "bonus_banana"), pev_origin, banana);
        if (get_distance_f(g_secretBanana, banana) > 1.0) log_amx("BALDI_BONUS level5 banana placement mismatch");
        BonusDoorState(false);
        return;
    }
    // 原场景关掉了 TestClicker 的寻路，两张脸里只有 TestEnemy 会追人。
    for (new i = 0; i < 2; i++) {
        new face = create_entity("info_target");
        if (!face) {
            set_fail_state("Cannot spawn level6 PlaceFace");
            return;
        }
        g_bonusFace[i] = face;
        entity_set_string(face, EV_SZ_classname, "baldi_bonus_face");
        entity_set_model(face, BONUS_FACE);
        entity_set_origin(face, g_testFaces[i]);
        set_pev(face, pev_solid, SOLID_NOT);
        set_pev(face, pev_movetype, MOVETYPE_NONE);
        set_pev(face, pev_rendermode, kRenderTransAlpha);
        set_pev(face, pev_renderamt, 255.0);
        set_pev(face, pev_scale, g_testFaceScale);
    }
    // 隔板在 x = -252.16 和 160，边缘都到 y = ±160。
    // 给两头各留一条能过人的路，剩下的交给学校那套寻路。
    new const Float:columns[] = { -284.16, -220.16, 128.0, 192.0 };
    g_nodeCount = 8;
    for (new n = 0; n < g_nodeCount; n++) {
        g_nodes[n][0] = columns[n / 2];
        g_nodes[n][1] = n % 2 ? 196.0 : -196.0;
        g_nodes[n][2] = 37.0;
        g_linkCount[n] = 0;
    }
    for (new from = 0; from < g_nodeCount; from++) {
        for (new to = 0; to < g_nodeCount; to++)
            if (to != from && ClearRoute(g_nodes[from], g_nodes[to])) g_links[from][g_linkCount[from]++] = to;
    }
}

StartBonus(id)
{
    g_state = STATE_PLAYING;
    g_question = -1;
    g_paused = false;
    g_flowSuspended = false;
    g_pauseAt = g_pauseTotal = 0.0;
    g_stamina = 100.0;
    g_runHeld = false;
    g_bonusPlayed = false;
    g_bonusEndAt = 0.0;
    ClearVoiceQueue();
    FlowMusic(-1);
    new Float:angles[3];
    if (g_scene == SCENE_SECRET) {
        BonusDoorState(false);
        entity_set_origin(id, g_secretSpawn);
        angles[1] = g_secretYaw;
    } else {
        for (new i = 0; i < 2; i++) entity_set_origin(g_bonusFace[i], g_testFaces[i]);
        g_bonusSpeed = g_bonusAudioUntil = 0.0;
        BonusWander(BaldiNow());
        entity_set_origin(id, g_testSpawn);
        angles[1] = g_testYaw;
    }
    set_pev(id, pev_angles, angles);
    set_pev(id, pev_v_angle, angles);
    set_pev(id, pev_fixangle, 1);
    set_pev(id, pev_velocity, g_zero);
    set_pev(id, pev_flags, pev(id, pev_flags) & ~FL_FROZEN);
    strip_user_weapons(id);
    remove_task(TASK_BONUS_READY);
    set_task(0.4, "BonusReady", TASK_BONUS_READY);
}

public BonusReady()
{
    if (!g_scene || !g_player || !is_user_alive(g_player)) return;
    // 出生回调结束后 CS 还可能补发装备。进彩蛋房得再收一回枪。
    strip_user_weapons(g_player);
    message_begin(MSG_ONE, get_user_msgid("HideWeapon"), _, g_player);
    write_byte(63);
    message_end();
    SendBaldiUI("C");
    SendBaldiUI("P|0");
    SendBaldiUI("F|0");
    SendBaldiHud();
    SendBaldiUI(g_scene == SCENE_SECRET ? "B|1" : "B|2");
    log_amx("BALDI_BONUS scene=%d ready", g_scene);
}

BonusDoorState(bool:open)
{
    g_bonusCloseAt = open ? BaldiNow() + 3.0 : 0.0;
    DoorVisibility(g_bonusDoor, !open);
    DoorVisibility(g_bonusOpenArt, open);
    set_pev(g_bonusDoor, pev_solid, open ? SOLID_NOT : SOLID_BSP);
    entity_set_origin(g_bonusDoor, g_zero);
}

bool:BonusTryDoor(id)
{
    if (g_scene != SCENE_SECRET || !BaldiCanAct(id)) return false;
    new Float:eye[3], Float:offset[3], Float:angles[3], Float:target[3];
    pev(id, pev_origin, eye);
    pev(id, pev_view_ofs, offset);
    pev(id, pev_v_angle, angles);
    engfunc(EngFunc_MakeVectors, angles);
    global_get(glb_v_forward, target);
    for (new k = 0; k < 3; k++) {
        eye[k] += offset[k];
        target[k] = eye[k] + target[k] * 16.0 * ORIGINAL_SCALE;
    }
    if (get_distance_f(eye, g_secretDoor) >= 15.0 * ORIGINAL_SCALE) return false;
    if (g_bonusCloseAt > 0.0) {
        // 门开了就没碰撞，射线当然打不中门板。改看准星有没有穿过原来
        // 64 × 128 的门洞，穿过才给开门时间续上三秒。
        new Float:rayY = target[1] - eye[1];
        if (floatabs(rayY) < 0.001) return false;
        new Float:fraction = (g_secretDoor[1] - eye[1]) / rayY;
        if (fraction < 0.0 || fraction > 1.0 ||
            floatabs(eye[0] + fraction * (target[0] - eye[0]) - g_secretDoor[0]) > 32.0 ||
            floatabs(eye[2] + fraction * (target[2] - eye[2]) - g_secretDoor[2]) > 64.0) return false;
        g_bonusCloseAt = BaldiNow() + 3.0;
        return true;
    }
    new doorTrace = create_tr2();
    engfunc(EngFunc_TraceLine, eye, target, IGNORE_MONSTERS, id, doorTrace);
    new hit = get_tr2(doorTrace, TR_pHit);
    free_tr2(doorTrace);
    if (hit != g_bonusDoor) return false;
    BonusDoorState(true);
    emit_sound(id, CHAN_BODY, g_doorSounds[0], VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    log_amx("BALDI_BONUS secret door opened");
    return true;
}

BonusInput(id)
{
    if (!BaldiCanAct(id)) return FMRES_IGNORED;
    if (g_scene == SCENE_TESTROOM) set_pev(id, pev_maxspeed, (g_runHeld && g_stamina > 0.0) ? 512.0 : 320.0);
    else ApplyOriginalMovement(id);
    new buttons = pev(id, pev_button);
    if ((buttons & ~pev(id, pev_oldbuttons)) & (IN_ATTACK | IN_USE)) BonusTryDoor(id);
    return FMRES_IGNORED;
}

BonusWander(Float:now)
{
    // 原版 29 个闲逛目标都指向同一个方块。走到边上就行，别让它一直拿脸撞墙。
    CopyVec(g_testCube, g_bonusGoal);
    g_bonusGoal[2] = 37.0;
    new Float:pos[3];
    pev(g_bonusFace[1], pev_origin, pos);
    g_bonusGoal[1] += pos[1] < g_testCube[1] ? -44.0 : 44.0;
    g_bonusWanderAt = now + 1.0;
    if (now >= g_bonusAudioUntil && random_float(0.0, 49.0) < 0.5) {
        engfunc(EngFunc_EmitAmbientSound, 0, g_testCube, BONUS_AUDIO, VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
        g_bonusAudioUntil = now + 1.845;
    }
}

BonusEnemyTick(const Float:player[3], Float:now)
{
    new Float:origin[3], Float:waypoint[3], Float:next[3];
    pev(g_bonusFace[1], pev_origin, origin);
    if (ClearSight(origin, player)) {
        CopyVec(player, g_bonusGoal);
        g_bonusGoal[2] = 37.0;
        g_bonusWanderAt = now + 1.0;
    } else if (now >= g_bonusWanderAt && g_bonusSpeed <= 32.0) BonusWander(now);
    origin[2] = 37.0;
    FindNextWaypoint(origin, g_bonusGoal, waypoint);
    new Float:distance = get_distance_f(origin, waypoint);
    if (distance < 0.1) {
        g_bonusSpeed = 0.0;
        return;
    }
    g_bonusSpeed = floatmin(112.0, g_bonusSpeed + 256.0 * TICK);
    new Float:step = floatmin(distance, g_bonusSpeed * TICK);
    for (new k = 0; k < 3; k++) next[k] = origin[k] + (waypoint[k] - origin[k]) * step / distance;
    if (!ClearRoute(origin, next)) {
        g_bonusSpeed = 0.0;
        return;
    }
    next[2] = g_testFaces[1][2];
    entity_set_origin(g_bonusFace[1], next);
}

BonusTick()
{
    if (!BaldiCanAct(g_player)) return;
    PlayerMovementTick();
    new Float:player[3], Float:now = BaldiNow();
    pev(g_player, pev_origin, player);
    if (g_scene == SCENE_TESTROOM) {
        BonusEnemyTick(player, now);
        return;
    }
    // 人还卡在门缝里时，到了三秒也先别关。
    if (g_bonusCloseAt > 0.0 && now >= g_bonusCloseAt &&
        (floatabs(player[1] - g_secretDoor[1]) > 20.0 || floatabs(player[0] - g_secretDoor[0]) > 50.0)) {
        BonusDoorState(false);
        engfunc(EngFunc_EmitAmbientSound, 0, g_secretDoor, g_doorSounds[1], VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    }
    if (!g_bonusPlayed && get_distance_f(player, g_secretFilename) <= 30.0 * ORIGINAL_SCALE + 16.0) {
        g_bonusPlayed = true;
        g_bonusEndAt = get_gametime() + g_flowSoundLength[FA_SECRET];
        FlowMusic(FA_SECRET, false);
        log_amx("BALDI_BONUS recording started duration=%.3f", g_flowSoundLength[FA_SECRET]);
    }
    if (g_bonusPlayed && get_gametime() >= g_bonusEndAt) {
        // 彩蛋录音播完还要回菜单，别照搬普通通关的 quit。
        g_state = STATE_WAITING;
        CmdBaldiMenu(g_player);
    }
}
