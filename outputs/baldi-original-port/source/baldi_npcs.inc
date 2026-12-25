// 角色逻辑在 GoldSrc 里重写，规则对照了 Classic 1.4.3 的第三方反编译版本。
// 坐标、贴图尺寸、路点和移动参数取自官方 level2。
// 寻路和锁门走引擎碰撞，跑步看 CS 的实际移动。跳绳用 HUD 模拟，推人靠改速度。
#define NPC_COUNT 6
#define NPC_PRINCIPAL 0
#define NPC_PLAYTIME 1
#define NPC_SWEEP 2
#define NPC_PRIZE 3
#define NPC_BULLY 4
#define BULLY_HULL_MODEL "models/w_antidote.mdl"
new g_bullyHullIndex, g_bullySpriteIndex;
#define NPC_CRAFTERS 5
#define ORIGINAL_SCALE 12.8
// BALDI_Data/level2 里的 CharacterController 20557 半径 2 米，Transform 6220 的 X、Z 缩放都是 1。
// 抓人用这个半径。走路还是用 CS 左右各 16 单位的碰撞盒，不然进教室得侧着身子。
#define PLAYER_TRIGGER_RADIUS (2.0 * ORIGINAL_SCALE)
#include "baldi_npc_scene.inc"
new const g_npcModel[NPC_COUNT][] = {
    "sprites/baldi_original/principal.spr", "sprites/baldi_original/playtime.spr",
    "sprites/baldi_original/sweep.spr", "sprites/baldi_original/prize_angles.spr",
    "sprites/baldi_original/bully.spr", "sprites/baldi_original/crafters.spr"
};
enum {
    NA_RUN, NA_ESCAPE, NA_15, NA_30, NA_45, NA_60, NA_99, NA_DETENTION,
    NA_SWEEPINTRO, NA_SWEEP, NA_LETSPLAY, NA_READY, NA_OOPS, NA_CONGRATS,
    NA_ONE, NA_TWO, NA_THREE, NA_FOUR, NA_FIVE, NA_FOUND, NA_LOST, NA_HUG,
    NA_FACULTY, NA_DRINK, NA_BULLY, NA_WHISTLE, NA_SCOLD1, NA_SCOLD2, NA_SCOLD3,
    NA_PT_SAD, NA_PT_WANDER1, NA_PT_WANDER2, NA_B_TAUNT1, NA_B_TAUNT2, NA_B_NOITEMS, NA_B_THANK1, NA_B_THANK2,
    NA_CFT_INTRO, NA_CFT_LOOP, NA_PRIZE_FOUND2, NA_PRIZE_LOST2, NA_PRIZE_HUG2, NA_PRIZE_RANDOM1, NA_PRIZE_RANDOM2,
    NA_DELAY, NA_COUNT
};
new const g_npcSound[NA_COUNT][] = {
    "pri_norunning", "pri_noescaping", "pri_15sec", "pri_30sec", "pri_45sec", "pri_60sec", "pri_99sec", "pri_detentionforyou",
    "gs_intro", "gs_gottasweep", "pt_letsplay", "pt_readygo", "pt_oops", "pt_congrats",
    "pt_1", "pt_2", "pt_3", "pt_4", "pt_5", "1pr_iseeyou", "1pr_havelost", "1pr_ihug",
    "pri_nofaculty", "pri_nodrinking", "pri_nobullying", "pri_whistle", "pri_knowbetter", "pri_whenlearn", "pri_yourparents",
    "pt_sad", "pt_wannaplay", "pt_laugh", "b_givegreat", "b_takecandy", "b_noitems", "b_donation", "b_takethat",
    "cft_intro", "cft_loop", "1pr_amcoming", "1pr_ohno", "1pr_marry", "1pr_beenprogrammed", "1pr_amlooking", "delay"
};
// 时长和上面的音频按相同顺序排列，排队播训话时就靠它算下一句什么时候接。
new const Float:g_npcSoundSeconds[NA_COUNT] = {
    1.754558, 2.819138, 1.557279, 1.469161, 1.819320, 1.860590, 2.047347, 1.714014,
    3.131066, 1.965986, 1.976236, 2.217506, 8.254739, 7.965760,
    1.219002, 1.137732, 1.079728, 1.462857, 1.288617, 2.786395, 3.622313, 2.925714,
    3.593424, 2.583855, 2.613016, 4.075102, 1.756871, 2.477098, 2.527710,
    3.886122, 2.600635, 1.741497, 11.369977, 11.451247, 13.668753, 11.927256, 12.542585,
    4.109932, 12.155646, 3.953197, 1.892426, 1.787937, 4.104127, 2.066576, 0.249977
};

new g_npc[NPC_COUNT], g_npcArt[NPC_COUNT], bool:g_npcSoundPresent[NA_COUNT];
new bool:g_npcDown[NPC_COUNT], Float:g_npcDamage[NPC_COUNT], g_npcShotMask;
new Float:g_npcReviveAt[NPC_COUNT];
new g_npcVoice[NPC_COUNT], g_pushSource;
// 有些角色的触发区还没玩家眼睛高。子弹按站姿图的宽高判定，免得瞄着脸打了个寂寞。
new const Float:g_npcHalfWidth[NPC_COUNT] = { 25.6, 32.0, 32.0, 32.0, 51.84, 32.0 };
new const Float:g_npcTop[NPC_COUNT] = { 104.0, 75.0, 128.0, 89.0, 127.0, 99.0 };
new Float:g_npcGoal[NPC_COUNT][3], Float:g_npcWaypoint[NPC_COUNT][3];
new Float:g_npcRoute[NPC_COUNT], Float:g_npcDoor[NPC_COUNT], Float:g_npcAudioCool[NPC_COUNT];
new bool:g_npcsStarted, bool:g_principalAngry, bool:g_playSeen, bool:g_prizeSeen, bool:g_playTouching;
new Float:g_ruleSeen, Float:g_principalPause, Float:g_detention, Float:g_guilt, g_guiltType, g_detentions;
new Float:g_sweepWait, g_sweepWanders, g_sweepState;
new Float:g_playCool, Float:g_prizeYaw, Float:g_prizeSpeed, Float:g_prizeGoalSpeed;
new bool:g_rope, bool:g_jumpRequested, bool:g_jumpButtonHeld, bool:g_runHeld, g_jumps;
new Float:g_stamina;
new Float:g_ropeWait, Float:g_ropePosition, Float:g_jumpHeight, Float:g_jumpVelocity, Float:g_ropeAnchor[3];
new Float:g_pushUntil;
new Float:g_prizeCrazy, Float:g_bullyWait, Float:g_bullyActiveTime, Float:g_bullyGuilt;
new bool:g_bullyActive, bool:g_bullySpoken, bool:g_bullyTouching, bool:g_principalBullySeen;
new Float:g_craftersAnger, Float:g_craftersForceShow, Float:g_craftersSpeed;
new bool:g_craftersAngry, bool:g_craftersGone, bool:g_craftersVisible, bool:g_wasInOffice;
new g_craftersTrigger;
new Float:g_npcStuckUntil[NPC_COUNT], Float:g_npcVelocity[NPC_COUNT];
new Float:g_npcVoiceUntil[NPC_COUNT], g_principalQueue[12], g_principalQueueCount;
new bool:g_prizeHugAnnounced, bool:g_playDisappointed, bool:g_playModelIsNone;
new Float:g_playWanderCool, Float:g_prizeTargetCool;
#define GUILT_RUNNING 1
#define GUILT_ESCAPE 2
#define GUILT_FACULTY 3
#define GUILT_DRINK 4
new const Float:g_officePlayer[3] = { 64.0, -64.0, 37.0 }; // Unity (10,4,160)
new const Float:g_officeTeacher[3] = { 64.0, 64.0, 37.0 }; // Unity (10,0,170)
new const g_detentionSeconds[5] = { 15, 30, 45, 60, 99 };

PrecacheNpcs()
{
    // 恶霸负责堵路，但 Xash 预测移动时会忽略纯贴图。
    // 借一个全透明的 Studio 模型撑起碰撞盒，恶霸本人照常单独画。
    g_bullyHullIndex = precache_model(BULLY_HULL_MODEL);
    precache_model("sprites/baldi_original/playtime_none.spr");
    for (new i = 0; i < NPC_COUNT; i++) {
        if (!file_exists(g_npcModel[i])) {
            log_amx("Missing original NPC asset: %s", g_npcModel[i]);
            set_fail_state("Missing original NPC sprite");
            return;
        }
        new spriteIndex = precache_model(g_npcModel[i]);
        if (i == NPC_BULLY) g_bullySpriteIndex = spriteIndex;
    }
    new audio[128], filename[136];
    for (new i = 0; i < NA_COUNT; i++) {
        formatex(audio, charsmax(audio), "baldi_original/npc/%s.wav", g_npcSound[i]);
        formatex(filename, charsmax(filename), "sound/%s", audio);
        g_npcSoundPresent[i] = bool:file_exists(filename);
        if (g_npcSoundPresent[i]) precache_sound(audio);
        else log_amx("Missing original NPC audio; omitted: %s", filename);
    }
}

InitNpcs()
{
    register_forward(FM_CmdStart, "NpcCmdStart");
    register_clcmd("+baldi_run", "StartRunning");
    register_clcmd("-baldi_run", "StopRunning");
    register_forward(FM_PlayerPostThink, "NpcPlayerPostThink", 1);
    register_forward(FM_UpdateClientData, "NpcClientData", 1);
}

SpawnNpcs()
{
    g_npcShotMask = 0;
    g_pushSource = -1;
    g_stamina = 100.0;
    g_runHeld = false;
    g_playDisappointed = false;
    g_playModelIsNone = false;
    g_playTouching = false;

    g_npcsStarted = false;
    g_principalAngry = false;
    g_playSeen = false;
    g_prizeSeen = false;
    g_ruleSeen = 0.0;
    g_principalPause = 0.0;
    g_detention = 0.0;
    g_detentions = 0;
    g_guilt = 0.0;

    g_sweepWait = random_float(120.0, 180.0);
    g_sweepWanders = 0;
    g_sweepState = 0;

    g_playCool = 0.0;
    g_prizeYaw = 90.0;
    g_prizeSpeed = 0.0;
    g_pushUntil = 0.0;

    g_prizeCrazy = 0.0;

    g_bullyWait = random_float(60.0, 120.0);
    g_bullyActiveTime = 0.0;
    g_bullyGuilt = 0.0;
    g_bullyActive = false;
    g_bullySpoken = false;
    g_bullyTouching = false;
    g_principalBullySeen = false;

    g_craftersAnger = 0.0;
    g_craftersForceShow = 0.0;
    g_craftersSpeed = 30.0 * ORIGINAL_SCALE;
    g_craftersAngry = false;
    g_craftersGone = false;
    g_craftersVisible = false;
    g_craftersTrigger = -1;

    g_wasInOffice = false;
    g_playWanderCool = 1.0;
    g_prizeTargetCool = 1.0;

    StopRope();
    g_principalQueueCount = 0;
    g_prizeHugAnnounced = false;

    for (new i = 0; i < NPC_COUNT; i++) {
        g_npcDown[i] = false;
        g_npcDamage[i] = 0.0;
        g_npcVoice[i] = -1;
        g_npcReviveAt[i] = 0.0;
        g_npc[i] = create_entity("info_target");
        g_npcArt[i] = create_entity("info_target");
        if (!g_npc[i] || !g_npcArt[i]) {
            set_fail_state("Could not create original NPC entities");
            return;
        }
        entity_set_string(g_npc[i], EV_SZ_classname, "baldi_original_npc");
        if (i == NPC_BULLY) {
            entity_set_model(g_npc[i], BULLY_HULL_MODEL);
            set_pev(g_npc[i], pev_rendermode, kRenderTransTexture);
            set_pev(g_npc[i], pev_renderamt, 0.0);
        } else entity_set_model(g_npc[i], g_npcModel[i]);

        new Float:mins[3], Float:maxs[3];
        mins[0] = mins[1] = -g_npcHalfWidth[i];
        mins[2] = -36.0;
        maxs[0] = maxs[1] = g_npcHalfWidth[i];
        maxs[2] = g_npcTop[i] - 37.0;
        entity_set_size(g_npc[i], mins, maxs);
        entity_set_float(g_npc[i], EV_FL_health, ACTOR_KO_DAMAGE);
        entity_set_float(g_npc[i], EV_FL_takedamage, DAMAGE_NO);
        entity_set_int(g_npc[i], EV_INT_solid, SOLID_NOT);
        entity_set_int(g_npc[i], EV_INT_movetype, MOVETYPE_NONE);
        entity_set_int(g_npc[i], EV_INT_effects, EF_NODRAW);
        entity_set_origin(g_npc[i], g_npcSpawn[i]);

        entity_set_string(g_npcArt[i], EV_SZ_classname, "baldi_original_npc_art");
        entity_set_model(g_npcArt[i], g_npcModel[i]);
        entity_set_int(g_npcArt[i], EV_INT_solid, SOLID_NOT);
        entity_set_int(g_npcArt[i], EV_INT_movetype, MOVETYPE_NONE);
        entity_set_int(g_npcArt[i], EV_INT_effects, EF_NODRAW);
        entity_set_int(g_npcArt[i], EV_INT_rendermode, kRenderTransAlpha);
        entity_set_float(g_npcArt[i], EV_FL_renderamt, 255.0);
        entity_set_float(g_npcArt[i], EV_FL_scale, g_npcScale[i]);

        g_npcRoute[i] = 0.0;
        g_npcDoor[i] = 0.0;
        g_npcAudioCool[i] = 0.0;
        g_npcStuckUntil[i] = 0.0;
        g_npcVelocity[i] = 0.0;
        g_npcVoiceUntil[i] = 0.0;
        PickNpcWander(i);
        if (i == NPC_SWEEP || i == NPC_CRAFTERS || i == NPC_BULLY) CopyVec(g_npcSpawn[i], g_npcGoal[i]);
        UpdateNpcArt(i);
    }
}

// 平时只有恶霸挡路。开枪时把看得见的角色临时挂到碰撞表上，算完这一枪就还原。
NpcSetSolid(ent, solid)
{
    new Float:origin[3];
    pev(ent, pev_origin, origin);
    set_pev(ent, pev_solid, solid);
    entity_set_origin(ent, origin);
}

NpcShotBegin()
{
    if (!g_npcsStarted || !BaldiCanAct(g_player)) return;
    for (new i = 0; i < NPC_COUNT; i++) {
        if (g_npcDown[i] || (pev(g_npcArt[i], pev_effects) & EF_NODRAW)) continue;
        set_pev(g_npc[i], pev_takedamage, DAMAGE_AIM);
        if (i != NPC_BULLY) NpcSetSolid(g_npc[i], SOLID_BBOX);
        // 子弹射线会去查 Studio 模型的命中盒。临时换回恶霸自己的贴图，免得打到借来的模型。
        else set_pev(g_npc[i], pev_modelindex, g_bullySpriteIndex);
        g_npcShotMask |= (1 << i);
    }
}

NpcShotEnd()
{
    for (new i = 0; i < NPC_COUNT; i++) {
        if (!(g_npcShotMask & (1 << i))) continue;
        set_pev(g_npc[i], pev_takedamage, DAMAGE_NO);
        if (i != NPC_BULLY) NpcSetSolid(g_npc[i], SOLID_NOT);
        else set_pev(g_npc[i], pev_modelindex, g_bullyHullIndex);
    }
    g_npcShotMask = 0;
}

bool:HitNpc(ent, attacker, Float:damage)
{
    new npc = -1;
    for (new i = 0; i < NPC_COUNT; i++) {
        if (ent == g_npc[i]) {
            npc = i;
            break;
        }
    }
    if (npc < 0 || !ent) return false;
    if (!g_npcsStarted || g_npcDown[npc] || !BaldiCanAct(attacker) || damage <= 0.0 ||
        (pev(g_npcArt[npc], pev_effects) & EF_NODRAW)) return true;
    g_npcDamage[npc] += damage;
    if (g_npcDamage[npc] < ACTOR_KO_DAMAGE) return true;

    g_npcDown[npc] = true;
    AwardSchoolKO(attacker);
    g_npcReviveAt[npc] = BaldiNow() + ACTOR_REVIVE_SECONDS;
    g_npcVelocity[npc] = 0.0;
    set_pev(ent, pev_takedamage, DAMAGE_NO);
    NpcSetSolid(ent, SOLID_NOT);
    if (g_npcVoice[npc] >= 0) {
        new audio[128];
        formatex(audio, charsmax(audio), "baldi_original/npc/%s.wav", g_npcSound[g_npcVoice[npc]]);
        emit_sound(ent, CHAN_VOICE, audio, 0.0, ATTN_NORM, SND_STOP, PITCH_NORM);
    }

    switch (npc) {
        case NPC_PRINCIPAL: {
            g_principalQueueCount = 0;
            g_principalAngry = false;
            g_principalBullySeen = false;
            if (g_detention > 0.0) DoorsUnlockOffice();
            g_detention = 0.0;
            g_guilt = 0.0;
            g_ruleSeen = 0.0;
        }
        case NPC_PLAYTIME: {
            if (g_rope) StopRope();
            g_playSeen = false;
            g_playTouching = false;
        }
        case NPC_SWEEP: g_sweepState = 0;
        case NPC_PRIZE: {
            g_prizeSpeed = 0.0;
            g_prizeSeen = false;
            g_prizeHugAnnounced = false;
        }
        case NPC_BULLY: {
            g_bullyActive = false;
            g_bullyTouching = false;
            g_bullyGuilt = 0.0;
            set_pev(ent, pev_effects, EF_NODRAW);
        }
        case NPC_CRAFTERS: {
            g_craftersAngry = false;
            g_craftersGone = true;
            g_craftersVisible = false;
        }
    }

    if (npc == g_pushSource && g_pushUntil > BaldiNow()) {
        new Float:velocity[3];
        pev(g_player, pev_velocity, velocity);
        velocity[0] = velocity[1] = 0.0;
        set_pev(g_player, pev_velocity, velocity);
        g_pushUntil = 0.0;
        g_pushSource = -1;
    }
    new Float:origin[3];
    pev(ent, pev_origin, origin);
    SetDownPose(g_npcArt[npc], origin, g_npcModel[npc], g_npcScale[npc]);
    SendBaldiHud();
    return true;
}

// 地图碰撞能查墙、家具和当前的门。大部分角色平时没实体碰撞，得自己留出间距。
bool:ReviveSpaceClear(ent, const Float:point[3], const Float:player[3])
{
    // 留够扫把迈出第一步的距离，也免得恶霸一复活就把人夹住。
    if (get_distance_f(point, player) < 128.0 || !ClearRoute(point, point)) return false;
    new Float:other[3];
    if (ent != g_teacher && g_aggressive && !g_teacherDown) {
        pev(g_teacher, pev_origin, other);
        if (get_distance_f(point, other) < 80.0) return false;
    }
    for (new i = 0; i < NPC_COUNT; i++) {
        if (ent == g_npc[i] || g_npcDown[i] || !g_npcsStarted || (pev(g_npcArt[i], pev_effects) & EF_NODRAW)) continue;
        pev(g_npc[i], pev_origin, other);
        if (get_distance_f(point, other) < 80.0) return false;
    }
    if (ent == g_npc[NPC_BULLY]) {
        // 恶霸比普通人宽，复活前要把四个角都试一遍。
        CopyVec(point, other);
        for (new i = 0; i < 4; i++) {
            other[0] = point[0] + ((i & 1) ? 36.0 : -36.0);
            other[1] = point[1] + ((i & 2) ? 36.0 : -36.0);
            if (!ClearRoute(point, other)) return false;
        }
    }
    return true;
}

bool:FindRevivePoint(ent, Float:result[3])
{
    new Float:origin[3], Float:player[3];
    pev(ent, pev_origin, origin);
    origin[2] = 37.0;
    pev(g_player, pev_origin, player);
    if (ReviveSpaceClear(ent, origin, player)) {
        CopyVec(origin, result);
        return true;
    }

    // 优先找同一条走廊里能直达的位置。门有可能正好关在倒地的人身上，这时连起点都在墙里。
    // 直达点比备用点远出两格（256）以上，就近复活。
    new reachable = -1, fallback = -1, Float:reachableDist = INF, Float:fallbackDist = INF;
    for (new n = 0; n < g_nodeCount; n++) {
        new Float:distance = get_distance_f(origin, g_nodes[n]);
        if (distance >= reachableDist || distance >= fallbackDist + 256.0) continue;
        if (!ReviveSpaceClear(ent, g_nodes[n], player)) continue;

        if (ClearRoute(origin, g_nodes[n])) {
            reachable = n;
            reachableDist = distance;
        } else if (distance < fallbackDist) {
            fallback = n;
            fallbackDist = distance;
        }
    }
    if (reachable < 0 || reachableDist > fallbackDist + 256.0) reachable = fallback;
    if (reachable < 0) return false;
    CopyVec(g_nodes[reachable], result);
    return true;
}

ActivateBully(const Float:origin[3])
{
    new ent = g_npc[NPC_BULLY];
    entity_set_origin(ent, origin);
    entity_set_size(ent, g_bullyMins, g_bullyMaxs);
    // 别用 EF_NODRAW 隐身，它会把恶霸的碰撞盒也从网络更新里抹掉。
    set_pev(ent, pev_effects, EF_NOINTERP);
    entity_set_int(ent, EV_INT_flags, FL_MONSTER);
    NpcSetSolid(ent, SOLID_BBOX);
    g_bullyActive = true;
    g_bullyActiveTime = 0.0;
    g_bullyGuilt = 0.0;
    g_bullyTouching = false;
    g_bullySpoken = false;
    UpdateNpcArt(NPC_BULLY);
    entity_set_int(g_npcArt[NPC_BULLY], EV_INT_effects, 0);
}

ReviveNpc(npc)
{
    new ent = g_npc[npc], art = g_npcArt[npc], Float:origin[3];
    if (!FindRevivePoint(ent, origin)) return;

    g_npcDown[npc] = false;
    g_npcDamage[npc] = 0.0;
    g_npcReviveAt[npc] = 0.0;
    g_npcVelocity[npc] = 0.0;
    g_npcRoute[npc] = 0.0;
    g_npcDoor[npc] = 0.0;
    g_npcVoice[npc] = -1;
    g_npcVoiceUntil[npc] = 0.0;
    g_npcAudioCool[npc] = 0.0;
    g_npcStuckUntil[npc] = 0.0;

    entity_set_origin(ent, origin);
    set_pev(ent, pev_health, ACTOR_KO_DAMAGE);
    entity_set_model(art, g_npcModel[npc]);
    set_pev(art, pev_angles, g_zero);
    set_pev(art, pev_frame, 0.0);
    set_pev(art, pev_scale, g_npcScale[npc]);
    set_pev(art, pev_effects, 0);
    CopyVec(origin, g_npcWaypoint[npc]);

    switch (npc) {
        case NPC_PRINCIPAL: {
            g_principalPause = 0.0;
            g_ruleSeen = 0.0;
            g_guilt = 0.0;
            PickNpcWander(npc);
        }
        case NPC_PLAYTIME: {
            g_playCool = 0.0;
            g_playDisappointed = false;
            g_playModelIsNone = false;
            g_playWanderCool = 1.0;
            PickNpcWander(npc);
        }
        case NPC_SWEEP: {
            g_sweepState = 0;
            g_sweepWanders = 0;
            g_sweepWait = 0.0;
            CopyVec(origin, g_npcGoal[npc]);
        }
        case NPC_PRIZE: {
            g_prizeCrazy = 0.0;
            g_prizeTargetCool = 1.0;
            g_prizeSpeed = 0.0;
            g_prizeGoalSpeed = 0.0;
            g_prizeYaw = 90.0;
            PickNpcWander(npc);
        }
        case NPC_BULLY: {
            ActivateBully(origin);
            return;
        }
        case NPC_CRAFTERS: {
            g_craftersVisible = true;
            g_craftersGone = false;
            g_craftersAngry = false;
            g_craftersTrigger = -1;
            g_craftersForceShow = 3.0;
            g_craftersAnger = 0.0;
            g_craftersSpeed = 30.0 * ORIGINAL_SCALE;
            CopyVec(origin, g_npcGoal[npc]);
        }
    }
    UpdateNpcArt(npc);
}

ClearNpcs()
{
    StopRope();
    g_principalQueueCount = 0;
    DoorsUnlockOffice();
    for (new i = 0; i < NPC_COUNT; i++) {
        if (g_npc[i] > 0 && is_valid_ent(g_npc[i])) remove_entity(g_npc[i]);
        if (g_npcArt[i] > 0 && is_valid_ent(g_npcArt[i])) remove_entity(g_npcArt[i]);
        g_npc[i] = 0;
        g_npcArt[i] = 0;
    }
    g_npcsStarted = false;
    g_detention = 0.0;
}

NpcAudio(npc, sound, bool:local = false)
{
    if (g_npcDown[npc] || sound < 0 || sound >= NA_COUNT || !g_npcSoundPresent[sound]) return;
    g_npcVoiceUntil[npc] = BaldiNow() + g_npcSoundSeconds[sound];
    new audio[128];
    formatex(audio, charsmax(audio), "baldi_original/npc/%s.wav", g_npcSound[sound]);
    if (local) client_cmd(g_player, "spk ^"%s^"", audio);
    else if (is_valid_ent(g_npc[npc])) {
        g_npcVoice[npc] = sound;
        emit_sound(g_npc[npc], CHAN_VOICE, audio, VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    }
}

PickNpcWander(npc)
{
    if (npc == NPC_PRINCIPAL)
        CopyVec(g_allTargets[floatround(random_float(0.0, float(ALL_TARGETS - 1)))], g_npcGoal[npc]);
    else
        CopyVec(g_hallTargets[floatround(random_float(0.0, float(HALL_TARGETS - 1)))], g_npcGoal[npc]);
    TryAmbience(g_npcGoal[npc]);
    g_npcRoute[npc] = 0.0;
}

UpdateNpcArt(npc)
{
    if (g_npcDown[npc]) return;
    if (!is_valid_ent(g_npc[npc]) || !is_valid_ent(g_npcArt[npc])) return;
    new Float:origin[3];
    pev(g_npc[npc], pev_origin, origin);
    origin[2] += g_npcArtOffset[npc];
    entity_set_origin(g_npcArt[npc], origin);
    if (npc == NPC_PLAYTIME) {
        if (g_playDisappointed && g_playCool <= 0.0) g_playDisappointed = false;
        if (g_playModelIsNone != g_playDisappointed) {
            entity_set_model(g_npcArt[npc],
                g_playDisappointed ? "sprites/baldi_original/playtime_none.spr" : g_npcModel[NPC_PLAYTIME]);
            g_playModelIsNone = g_playDisappointed;
        }
        // 原版动画第 0 到 6 帧每隔 1/12 秒换一张，整轮却只有 31/60 秒。
        // 最后一张只闪 1/60 秒，没少算。
        new Float:phase = BaldiNow();
        phase -= float(floatround(phase / 0.516666651, floatround_floor)) * 0.516666651;
        entity_set_float(g_npcArt[npc], EV_FL_frame,
            g_playDisappointed ? 0.0 : float(clamp(floatround(phase * 12.0, floatround_floor), 0, 6)));
    }
    if (npc == NPC_PRIZE && g_player && is_user_alive(g_player)) {
        new Float:player[3];
        pev(g_player, pev_origin, player);
        // 按原版 atan2(z, x) 加 Unity 偏航角选朝向。Unity 的角度等于 90 度减去 GoldSrc 的角度。
        new Float:angle = floatatan2(player[1] - origin[1], player[0] - origin[0], degrees) + 90.0 - g_prizeYaw;
        while (angle < 0.0) angle += 360.0;
        while (angle >= 360.0) angle -= 360.0;
        entity_set_float(g_npcArt[npc], EV_FL_frame, float(floatround(angle / 22.5) % 16));
    }
}

NpcsTick(const Float:player[3], Float:now)
{
    if (!g_aggressive) return;
    if (!g_npcsStarted) {
        g_npcsStarted = true;
        for (new i = 0; i < NPC_BULLY; i++) entity_set_int(g_npcArt[i], EV_INT_effects, 0);
    }

    for (new i = 0; i < NPC_COUNT; i++) {
        if (g_npcDown[i] && now >= g_npcReviveAt[i]) ReviveNpc(i);
    }

    if (g_guilt > 0.0) g_guilt = floatmax(0.0, g_guilt - TICK);
    if (g_detention > 0.0) {
        g_detention = floatmax(0.0, g_detention - TICK);
        if (g_detention <= 0.0) DoorsUnlockOffice();
        if (g_wasInOffice && !InsideOffice(player)) ResetOriginalGuilt(GUILT_ESCAPE, g_detention);
    }
    g_wasInOffice = InsideOffice(player);
    if (g_principalPause > 0.0) g_principalPause -= TICK;
    if (g_playCool > 0.0) g_playCool -= TICK;
    new Float:velocity[3];
    pev(g_player, pev_velocity, velocity);
    velocity[2] = 0.0;
    // 原地按 Shift 不算跑。被推着走、跳绳也不算，校长不能乱开罚单。
    if (g_runHeld && g_stamina > 0.0 && !g_rope && now >= g_pushUntil && vector_length(velocity) > 0.1) {
        ResetOriginalGuilt(GUILT_RUNNING, 0.1);
    }

    if (g_rope) RopeTick(player);
    PrincipalVoiceTick(now);
    if (!SchoolDazed(NPC_PRINCIPAL, now)) PrincipalTick(player, now);
    // 校长可能刚把人拎回办公室。立刻重读坐标，不然跳绳女孩还能在走廊抓到上一个你。
    new Float:currentPlayer[3];
    pev(g_player, pev_origin, currentPlayer);
    if (!SchoolDazed(NPC_PLAYTIME, now)) PlaytimeTick(currentPlayer, now);
    if (!SchoolDazed(NPC_SWEEP, now)) SweepTick(currentPlayer, now);
    if (!SchoolDazed(NPC_PRIZE, now)) PrizeTick(currentPlayer, now);
    BullyTick(currentPlayer);
    if (!SchoolDazed(NPC_CRAFTERS, now)) CraftersTick(currentPlayer, now);
}

bool:InsideOffice(const Float:pos[3])
{
    // 校长和玩家的触发半径都是 2 米。整个圆离开办公室，才算触发 OnTriggerExit。
    new Float:dx = pos[0] - floatclamp(pos[0], -160.0, 288.0);
    new Float:dy = pos[1] - floatclamp(pos[1], -288.0, 288.0);
    return dx * dx + dy * dy <= PLAYER_TRIGGER_RADIUS * PLAYER_TRIGGER_RADIUS;
}

PrincipalTick(const Float:player[3], Float:now)
{
    if (g_npcDown[NPC_PRINCIPAL]) return;
    new Float:origin[3];
    pev(g_npc[NPC_PRINCIPAL], pev_origin, origin);
    if (g_principalPause > 0.0) return;

    if (!g_principalAngry) {
        if (g_guilt > 0.0 && !InsideOffice(origin) && SchoolSeesPlayer(origin, player)) g_ruleSeen += TICK;
        else g_ruleSeen = 0.0;
        if (g_ruleSeen >= 0.5) {
            g_principalAngry = true;
            g_ruleSeen = 0.0;
            g_npcRoute[NPC_PRINCIPAL] = 0.0;
            g_principalQueueCount = 0; // 原版 CorrectPlayer 会清掉上次没念完的训话。
            new speech = NA_RUN;
            if (g_guiltType == GUILT_ESCAPE) speech = NA_ESCAPE;
            else if (g_guiltType == GUILT_FACULTY) speech = NA_FACULTY;
            else if (g_guiltType == GUILT_DRINK) speech = NA_DRINK;
            QueuePrincipalVoice(speech);
        }
    }

    if (g_principalAngry) {
        CopyVec(player, g_npcGoal[NPC_PRINCIPAL]);
        g_npcGoal[NPC_PRINCIPAL][2] = 37.0;
        if (NpcPlayerOverlap(NPC_PRINCIPAL, origin, player) && !InsideOffice(origin) && ClearSight(origin, player)) {
            DetainPlayer();
            return;
        }
    } else if (g_bullyActive && g_bullyGuilt > 0.0 && !InsideOffice(origin)) {
        new Float:bully[3];
        pev(g_npc[NPC_BULLY], pev_origin, bully);
        if (SchoolSeesPlayer(origin, bully)) {
            CopyVec(bully, g_npcGoal[NPC_PRINCIPAL]);
            if (!g_principalBullySeen) {
                NpcAudio(NPC_PRINCIPAL, NA_BULLY);
                g_principalBullySeen = true;
            }
            if (get_distance_f(origin, bully) < 80.0) {
                ResetBully();
                g_principalBullySeen = false;
                PickNpcWander(NPC_PRINCIPAL);
            }
        }
    } else if (now >= g_npcStuckUntil[NPC_PRINCIPAL] && g_npcVelocity[NPC_PRINCIPAL] <= ORIGINAL_SCALE) {
        PickNpcWander(NPC_PRINCIPAL);
        g_npcStuckUntil[NPC_PRINCIPAL] = now + 1.0;
        if (random_float(0.0, 10.0) <= 1.0) NpcAudio(NPC_PRINCIPAL, NA_WHISTLE);
        g_principalBullySeen = false;
    }
    // 校长追人可以穿门，隔着门抓人可不行。
    // 只有寻路和移动时忽略门，算接触之前就得把门的碰撞补上。
    if (g_principalAngry) PrincipalDoors(true);
    NpcMove(NPC_PRINCIPAL, 30.0 * ORIGINAL_SCALE, now);
    if (g_principalAngry) PrincipalDoors(false);

    new Float:moved[3];
    pev(g_npc[NPC_PRINCIPAL], pev_origin, moved);
    if (g_principalAngry && !InsideOffice(moved)
        && NpcSweptPlayerContact(NPC_PRINCIPAL, origin, moved, player)) DetainPlayer();
}

DetainPlayer()
{
    StopRope();
    g_pushSource = -1;
    g_pushUntil = 0.0;
    entity_set_origin(g_player, g_officePlayer);
    set_pev(g_player, pev_velocity, g_zero);
    new Float:angles[3] = { 0.0, 90.0, 0.0 };
    set_pev(g_player, pev_angles, angles);
    set_pev(g_player, pev_v_angle, angles);
    set_pev(g_player, pev_fixangle, 1);
    entity_set_origin(g_npc[NPC_PRINCIPAL], g_officeTeacher);
    UpdateNpcArt(NPC_PRINCIPAL);
    g_detention = float(g_detentionSeconds[g_detentions]);
    QueuePrincipalVoice(NA_DELAY);
    QueuePrincipalVoice(NA_15 + g_detentions);
    QueuePrincipalVoice(NA_DETENTION);
    QueuePrincipalVoice(NA_SCOLD1 + floatround(random_float(0.0, 2.0)));
    if (g_detentions < 4) g_detentions++;
    g_principalAngry = false;
    g_principalPause = 5.0;
    g_guilt = 0.0;
    g_ruleSeen = 0.0;
    PickNpcWander(NPC_PRINCIPAL);
    // 直接锁住地图里那扇办公室门。
    DoorsLockOffice(g_detention);
    BaldiHear(g_officeTeacher, 8.0);
    g_wasInOffice = true;
    client_print(g_player, print_chat,
        "[Baldi] Detention for %d seconds! No running. Release Shift to walk.", floatround(g_detention));
}

PlaytimeTick(const Float:player[3], Float:now)
{
    if (g_npcDown[NPC_PLAYTIME]) return;
    if (g_rope) {
        UpdateNpcArt(NPC_PLAYTIME);
        return;
    }
    g_playWanderCool = floatmax(0.0, g_playWanderCool - TICK);
    new Float:origin[3];
    pev(g_npc[NPC_PLAYTIME], pev_origin, origin);
    // PlayerScript 靠 OnTriggerEnter 开局。一直贴着她，冷却结束也不会再来一轮，得先分开。
    new bool:touching = NpcPlayerOverlap(NPC_PLAYTIME, origin, player) && ClearSight(origin, player);
    if (touching && !g_playTouching && g_playCool <= 0.0) {
        StartRope(player);
        return;
    }
    g_playTouching = touching;
    new bool:seen = g_playCool <= 0.0 && get_distance_f(origin, player) <= 80.0 * ORIGINAL_SCALE
        && SchoolSeesPlayer(origin, player);
    if (seen) {
        if (!g_playSeen) NpcAudio(NPC_PLAYTIME, NA_LETSPLAY);
        g_playSeen = true;
        g_playWanderCool = 0.2;
        CopyVec(player, g_npcGoal[NPC_PLAYTIME]);
        g_npcGoal[NPC_PLAYTIME][2] = 37.0;
    } else if (g_playWanderCool <= 0.0 && (g_playSeen || g_npcVelocity[NPC_PLAYTIME] <= ORIGINAL_SCALE)) {
        PickNpcWander(NPC_PLAYTIME);
        g_playSeen = false;
        g_playWanderCool = 1.0;
        if (now >= g_npcVoiceUntil[NPC_PLAYTIME])
            NpcAudio(NPC_PLAYTIME, random_num(0, 1) ? NA_PT_WANDER1 : NA_PT_WANDER2);
    }
    NpcMove(NPC_PLAYTIME, (g_playSeen ? 20.0 : 15.0) * ORIGINAL_SCALE, now);
    new Float:moved[3];
    pev(g_npc[NPC_PLAYTIME], pev_origin, moved);
    // 闲逛时迎面撞上也算。PlayerScript 看有没有碰到，没要求她先发现你。
    if (!g_playTouching && g_playCool <= 0.0 && NpcSweptPlayerContact(NPC_PLAYTIME, origin, moved, player)) {
        StartRope(player);
        return;
    }
    g_playTouching = NpcPlayerOverlap(NPC_PLAYTIME, moved, player) && ClearSight(moved, player);
}

StartRope(const Float:player[3])
{
    // 原版开跳前她会瞬移后退 10 米。这里让 MoveActor 沿路查墙，别一退退到校外去。
    new Float:play[3], Float:back[3], Float:dx, Float:dy, Float:length;
    pev(g_npc[NPC_PLAYTIME], pev_origin, play);
    dx = player[0] - play[0];
    dy = player[1] - play[1];
    length = floatsqroot(dx * dx + dy * dy);
    if (length > 0.1) {
        back[0] = play[0] - dx / length * 10.0 * ORIGINAL_SCALE;
        back[1] = play[1] - dy / length * 10.0 * ORIGINAL_SCALE;
        back[2] = 37.0;
        MoveActor(g_npc[NPC_PLAYTIME], play, back);
        UpdateNpcArt(NPC_PLAYTIME);
    }

    g_rope = true;
    g_playTouching = true;
    g_jumps = 0;
    g_ropeWait = 1.0;
    g_ropePosition = -1.0;
    g_jumpHeight = 0.0;
    g_jumpVelocity = 0.0;
    g_jumpRequested = false;
    g_playCool = 15.0;
    CopyVec(player, g_ropeAnchor);
    set_pev(g_player, pev_velocity, g_zero);
    NpcAudio(NPC_PLAYTIME, NA_READY, true);
    client_print(g_player, print_chat, "[Baldi] Playtime: jump 5 ropes! SPACE jumps; time it as the rope reaches zero.");
}

StopRope()
{
    g_rope = false;
    g_jumpRequested = false;
    g_jumpButtonHeld = false;
    g_jumpHeight = 0.0;
    g_jumpVelocity = 0.0;
    if (g_player && is_user_alive(g_player)) {
        new Float:view[3];
        pev(g_player, pev_view_ofs, view);
        view[2] = (pev(g_player, pev_flags) & FL_DUCKING) ? 12.0 : 27.0;
        set_pev(g_player, pev_view_ofs, view);
    }
}

RopeTick(const Float:player[3])
{
    // 扫把或 First Prize 把人推离起点 1 米，这轮跳绳就算了。
    if (get_distance_f(player, g_ropeAnchor) >= ORIGINAL_SCALE) {
        StopRope();
        return;
    }

    g_playCool = 15.0;
    if (g_jumpRequested && g_jumpHeight <= 0.0) g_jumpVelocity = 5.0;
    g_jumpRequested = false;
    g_jumpVelocity -= 10.0 * TICK;
    g_jumpHeight = floatmax(0.0, g_jumpHeight + g_jumpVelocity * TICK);
    if (g_jumpHeight <= 0.0) g_jumpVelocity = 0.0;
    if (g_ropeWait > 0.0) {
        g_ropeWait -= TICK;
        if (g_ropeWait <= 0.0) g_ropePosition = 1.0;
        return;
    }

    g_ropePosition -= TICK;
    if (g_ropePosition > 0.0) return;
    if (g_jumpHeight > 0.2) {
        NpcAudio(NPC_PLAYTIME, NA_ONE + g_jumps, true);
        g_jumps++;
        g_ropeWait = 0.5;
        if (g_jumps >= 5) {
            NpcAudio(NPC_PLAYTIME, NA_CONGRATS, true);
            StopRope();
        }
    } else {
        g_jumps = 0;
        g_ropeWait = 2.0;
        NpcAudio(NPC_PLAYTIME, NA_OOPS, true);
    }
    g_ropePosition = -1.0;
}

public NpcCmdStart(id, command, seed)
{
    if (id != g_player || !g_rope || !BaldiCanAct(id)) return FMRES_IGNORED;
    new buttons = get_uc(command, UC_Buttons);
    if ((buttons & IN_JUMP) && !g_jumpButtonHeld) g_jumpRequested = true;
    g_jumpButtonHeld = bool:(buttons & IN_JUMP);
    set_uc(command, UC_ForwardMove, 0.0);
    set_uc(command, UC_SideMove, 0.0);
    set_uc(command, UC_Buttons, buttons & ~(IN_JUMP | IN_DUCK));
    return FMRES_HANDLED;
}

public NpcPlayerPostThink(id)
{
    if (id != g_player || !is_user_alive(id)) return FMRES_IGNORED;
    new Float:view[3];
    pev(id, pev_view_ofs, view);
    view[2] = OriginalEyeOffset(id);
    set_pev(id, pev_view_ofs, view);
    if (!g_scene && g_collected >= BOOKS && BaldiCanAct(id)) {
        new Float:pos[3];
        pev(id, pev_origin, pos);
        CheckExits(pos, BaldiNow());
    }
    return FMRES_IGNORED;
}

SweepTick(const Float:player[3], Float:now)
{
    if (g_npcDown[NPC_SWEEP]) return;
    new Float:origin[3];
    pev(g_npc[NPC_SWEEP], pev_origin, origin);
    if (g_sweepState == 0) {
        g_sweepWait -= TICK;
        if (g_sweepWait <= 0.0) {
            g_sweepState = 1;
            g_sweepWanders = 1;
            PickNpcWander(NPC_SWEEP);
            g_npcStuckUntil[NPC_SWEEP] = now + 1.0;
            NpcAudio(NPC_SWEEP, NA_SWEEPINTRO);
        }
    }
    if (g_sweepState == 1 && g_npcVelocity[NPC_SWEEP] <= 0.1 * ORIGINAL_SCALE
        && now >= g_npcStuckUntil[NPC_SWEEP] && g_sweepWanders < 5) {
        g_sweepWanders++;
        PickNpcWander(NPC_SWEEP);
        g_npcStuckUntil[NPC_SWEEP] = now + 1.0;
    }
    if (g_sweepWanders >= 5) {
        // 原版 GoHome 一掉头就开始计下次出勤，回程也算休息。
        CopyVec(g_npcSpawn[NPC_SWEEP], g_npcGoal[NPC_SWEEP]);
        g_npcRoute[NPC_SWEEP] = 0.0;
        g_sweepState = 0;
        g_sweepWanders = 0;
        g_sweepWait = random_float(120.0, 180.0);
    }
    NpcMove(NPC_SWEEP, 50.0 * ORIGINAL_SCALE, now);
    NpcPush(NPC_SWEEP, origin, player, now);
}

PrizeTick(const Float:player[3], Float:now)
{
    if (g_npcDown[NPC_PRIZE]) return;
    if (g_prizeCrazy > 0.0) {
        g_prizeCrazy = floatmax(0.0, g_prizeCrazy - TICK);
        g_prizeSpeed = 0.0;
        g_prizeYaw -= 180.0 * TICK;
        UpdateNpcArt(NPC_PRIZE);
        return;
    }
    new Float:origin[3];
    pev(g_npc[NPC_PRIZE], pev_origin, origin);
    g_prizeTargetCool = floatmax(0.0, g_prizeTargetCool - TICK);

    new bool:seen = SchoolSeesPlayer(origin, player);
    if (seen) {
        if (!g_prizeSeen && now >= g_npcVoiceUntil[NPC_PRIZE])
            NpcAudio(NPC_PRIZE, random_num(0, 1) ? NA_FOUND : NA_PRIZE_FOUND2);
        g_prizeSeen = true;
        g_prizeTargetCool = 0.5;
        CopyVec(player, g_npcGoal[NPC_PRIZE]);
        g_npcGoal[NPC_PRIZE][2] = 37.0;
        // 看得见玩家就每次更新目标。沿用 0.4 秒前的路点，First Prize 会在你身后刹车，推不动人。
        CopyVec(g_npcGoal[NPC_PRIZE], g_npcWaypoint[NPC_PRIZE]);
        g_npcRoute[NPC_PRIZE] = now + 0.4;
        g_prizeGoalSpeed = 100.0 * ORIGINAL_SCALE;
    } else {
        g_prizeGoalSpeed = 5.0 * ORIGINAL_SCALE;
        if (g_prizeSeen && g_prizeTargetCool <= 0.0) {
            if (now >= g_npcVoiceUntil[NPC_PRIZE]) NpcAudio(NPC_PRIZE, random_num(0, 1) ? NA_LOST : NA_PRIZE_LOST2);
            g_prizeSeen = false;
            PrizeWander(now);
        } else if (g_prizeTargetCool <= 0.0 && g_npcVelocity[NPC_PRIZE] <= ORIGINAL_SCALE
            && get_distance_f(origin, g_npcGoal[NPC_PRIZE]) < 5.0 * ORIGINAL_SCALE) PrizeWander(now);
    }

    if (now >= g_npcRoute[NPC_PRIZE]) {
        FindNextWaypoint(origin, g_npcGoal[NPC_PRIZE], g_npcWaypoint[NPC_PRIZE]);
        g_npcRoute[NPC_PRIZE] = now + 0.4;
    }

    new Float:targetYaw = floatatan2(g_npcWaypoint[NPC_PRIZE][1] - origin[1],
        g_npcWaypoint[NPC_PRIZE][0] - origin[0], degrees);
    new Float:turnAngle = targetYaw - g_prizeYaw;
    while (turnAngle > 180.0) turnAngle -= 360.0;
    while (turnAngle < -180.0) turnAngle += 360.0;
    if (floatabs(turnAngle) >= 5.0) {
        g_prizeYaw += (turnAngle > 0.0 ? 1.0 : -1.0) * 15.0 * TICK;
        g_prizeSpeed = 0.0;
        UpdateNpcArt(NPC_PRIZE);
        return;
    }
    g_prizeYaw = targetYaw;
    // 照原版 NavMeshAgent 的参数来，转速 15、加速度 10，追人时速度上限 100。
    if (g_prizeSpeed < g_prizeGoalSpeed)
        g_prizeSpeed = floatmin(g_prizeGoalSpeed, g_prizeSpeed + 10.0 * ORIGINAL_SCALE * TICK);
    else
        g_prizeSpeed = floatmax(g_prizeGoalSpeed, g_prizeSpeed - 10.0 * ORIGINAL_SCALE * TICK);
    NpcMove(NPC_PRIZE, g_prizeSpeed, now);
    if (g_prizeSpeed > 5.0 * ORIGINAL_SCALE) NpcPush(NPC_PRIZE, origin, player, now);
}

NpcMove(npc, Float:speed, Float:now)
{
    if (ItemsBlocksActor(g_npc[npc], now)) {
        g_npcVelocity[npc] = 0.0;
        return;
    }
    new Float:origin[3], Float:delta[3], Float:next[3];
    pev(g_npc[npc], pev_origin, origin);
    if (now >= g_npcRoute[npc]) {
        FindNextWaypoint(origin, g_npcGoal[npc], g_npcWaypoint[npc]);
        g_npcRoute[npc] = now + 0.4;
    }

    if (now >= g_npcDoor[npc] && !(npc == NPC_PRINCIPAL && g_principalAngry)) {
        OpenNearbyDoors(origin, g_npc[npc]);
        g_npcDoor[npc] = now + 1.0;
    }

    delta[0] = g_npcWaypoint[npc][0] - origin[0];
    delta[1] = g_npcWaypoint[npc][1] - origin[1];
    new Float:length = vector_length(delta);
    if (length < 0.1) {
        g_npcVelocity[npc] = 0.0;
        return;
    }
    new Float:step = floatmin(length, speed * TICK);
    next[0] = origin[0] + delta[0] * step / length;
    next[1] = origin[1] + delta[1] * step / length;
    next[2] = 37.0;
    MoveActor(g_npc[npc], origin, next);
    UpdateNpcArt(npc);
    pev(g_npc[npc], pev_origin, next);
    g_npcVelocity[npc] = get_distance_f(origin, next) / TICK;
}

MoveActor(ent, const Float:origin[3], Float:next[3])
{
    new trace = create_tr2();
    engfunc(EngFunc_TraceHull, origin, next, IGNORE_MONSTERS, HULL_HUMAN, g_teacher, trace);
    if (!get_tr2(trace, TR_StartSolid) && !get_tr2(trace, TR_AllSolid)) {
        get_tr2(trace, TR_vecEndPos, next);
        entity_set_origin(ent, next);
    }
    free_tr2(trace);
}

NpcPush(npc, const Float:previous[3], const Float:player[3], Float:now)
{
    if (g_npcDown[npc]) return;
    new Float:origin[3], Float:pushVelocity[3];
    pev(g_npc[npc], pev_origin, origin);
    pushVelocity[0] = (origin[0] - previous[0]) / TICK;
    pushVelocity[1] = (origin[1] - previous[1]) / TICK;
    if (vector_length(pushVelocity) < 1.0) return;
    // 用实际位移算推力。First Prize 撞墙已经停了，就该松手，别把人粘在拐角。
    if (npc == NPC_PRIZE && (vector_length(pushVelocity) <= 5.0 * ORIGINAL_SCALE || g_principalPause > 0.0)) return;

    new Float:radius = (g_actorTriggerMax[npc + 1][0] - g_actorTriggerMin[npc + 1][0]) * 0.5;
    if (NpcSweptPlayerContact(npc, previous, origin, player)) {
        new Float:playerVelocity[3];
        pev(g_player, pev_velocity, playerVelocity);
        if (npc == NPC_PRIZE) {
            // PlayerScript.PlayerMove 把朝向分量取整，把玩家拉到前方 3 米，再叠上 1.2 倍车速。
            // 把这一步的位移换成速度，交给 GoldSrc 拦住墙和关着的门。
            new Float:frontX = float(floatround(floatcos(g_prizeYaw, degrees))) * 3.0 * ORIGINAL_SCALE;
            new Float:frontY = float(floatround(floatsin(g_prizeYaw, degrees))) * 3.0 * ORIGINAL_SCALE;
            playerVelocity[0] = pushVelocity[0] * 1.2 + (origin[0] + frontX - player[0]) / TICK;
            playerVelocity[1] = pushVelocity[1] * 1.2 + (origin[1] + frontY - player[1]) / TICK;
        } else {
            playerVelocity[0] = pushVelocity[0] + playerVelocity[0] * 0.3;
            playerVelocity[1] = pushVelocity[1] + playerVelocity[1] * 0.3;
        }
        if (!OriginalBootsActive()) {
            set_pev(g_player, pev_velocity, playerVelocity);
            g_pushUntil = now + 1.0;
            g_pushSource = npc;
        }
        if (npc == NPC_SWEEP && now >= g_npcVoiceUntil[npc]) NpcAudio(npc, NA_SWEEP);
        if (npc == NPC_PRIZE && !g_prizeHugAnnounced && now >= g_npcVoiceUntil[npc]) {
            NpcAudio(npc, random_num(0, 1) ? NA_HUG : NA_PRIZE_HUG2);
            g_prizeHugAnnounced = true;
        }
    }

    // 扫把也能把别人扫走。循环从 -1 开始，巴迪也得跟着走，照样得查墙。
    if (npc != NPC_SWEEP) return;
    for (new actor = -1; actor < NPC_COUNT; actor++) {
        if (actor < 0 ? g_teacherDown : g_npcDown[actor]) continue;
        if (actor == NPC_SWEEP || actor == NPC_BULLY || (actor == NPC_CRAFTERS && g_craftersGone)) continue;
        new ent = actor < 0 ? g_teacher : g_npc[actor];
        new Float:other[3], Float:next[3];
        pev(ent, pev_origin, other);
        new Float:otherRadius = (g_actorTriggerMax[actor + 1][0] - g_actorTriggerMin[actor + 1][0]) * 0.5;
        if (SegmentDistance(previous, origin, other) >= radius + otherRadius) continue;
        if (!ClearSight(origin, other)) continue;
        next[0] = other[0] + pushVelocity[0] * TICK;
        next[1] = other[1] + pushVelocity[1] * TICK;
        next[2] = 37.0;
        MoveActor(ent, other, next);
        if (actor < 0) {
            pev(ent, pev_origin, next);
            UpdateArt(next, 4.0);
        } else {
            UpdateNpcArt(actor);
        }
    }
}

Float:SegmentDistance(const Float:a[3], const Float:b[3], const Float:p[3])
{
    new Float:dx = b[0] - a[0], Float:dy = b[1] - a[1];
    new Float:lengthSquared = dx * dx + dy * dy;
    new Float:along = lengthSquared > 0.01 ? ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / lengthSquared : 0.0;
    along = floatclamp(along, 0.0, 1.0);
    dx = p[0] - a[0] - along * dx;
    dy = p[1] - a[1] - along * dy;
    return floatsqroot(dx * dx + dy * dy);
}

public StartRunning(id)
{
    if (BaldiCanAct(id)) g_runHeld = true;
    return PLUGIN_HANDLED;
}

public StopRunning(id)
{
    if (id == g_player) g_runHeld = false;
    return PLUGIN_HANDLED;
}

ApplyOriginalMovement(id)
{
    new Float:speed = (g_runHeld && g_stamina > 0.0) ? 16.0 * ORIGINAL_SCALE : 10.0 * ORIGINAL_SCALE;
    // AWP 开镜照旧限速，射击逻辑归 CS 管。
    new Float:fov;
    pev(id, pev_fov, fov);
    if (get_user_weapon(id) == CSW_AWP && fov > 0.0 && fov < 90.0) speed = floatmin(speed, 150.0);
    set_pev(id, pev_maxspeed, speed);
}

PlayerMovementTick()
{
    new Float:velocity[3];
    pev(g_player, pev_velocity, velocity);
    velocity[2] = 0.0;
    if (vector_length(velocity) > 0.1) {
        if (g_runHeld && g_stamina > 0.0) {
            g_stamina -= 10.0 * TICK;
            if (g_stamina <= 0.0) g_stamina = -5.0;
        }
    } else if (g_stamina < 100.0) g_stamina = floatmin(100.0, g_stamina + 10.0 * TICK);
}

Float:OriginalEyeOffset(id)
{
    // 原版眼睛离地 5 米，换算后是 64。CS 站立时身体中心在 37，视点再抬 27。
    // 蹲下时仍用 CS 的碰撞盒和视点。
    return g_rope ? 27.0 + g_jumpHeight * ORIGINAL_SCALE : ((pev(id, pev_flags) & FL_DUCKING) ? 12.0 : 27.0);
}

public NpcClientData(id, sendweapons, cd)
{
    if (id != g_player || !is_user_alive(id)) return FMRES_IGNORED;
    new Float:view[3];
    get_cd(cd, CD_ViewOfs, view);
    view[2] = OriginalEyeOffset(id);
    set_cd(cd, CD_ViewOfs, view);
    return FMRES_HANDLED;
}

// PlayerScript.ResetGuilt 只接受时长不短于剩余时间的违规，别想靠跑两步把溜出办公室的账抹了。
ResetOriginalGuilt(type, Float:duration)
{
    if (duration >= g_guilt) {
        g_guilt = duration;
        g_guiltType = type;
    }
}

DisappointPlaytime()
{
    StopRope();
    g_playCool = 15.0;
    g_playDisappointed = true;
    UpdateNpcArt(NPC_PLAYTIME);
    NpcAudio(NPC_PLAYTIME, NA_PT_SAD, true);
}

PrizeGoCrazy()
{
    g_prizeCrazy = 15.0;
    g_prizeSpeed = 0.0;
}

ResetBully()
{
    g_bullyActive = false;
    g_bullySpoken = false;
    g_bullyTouching = false;
    g_bullyActiveTime = 0.0;
    g_bullyGuilt = 0.0;
    g_bullyWait = random_float(60.0, 120.0);
    NpcSetSolid(g_npc[NPC_BULLY], SOLID_NOT);
    set_pev(g_npc[NPC_BULLY], pev_effects, EF_NODRAW);
    entity_set_int(g_npcArt[NPC_BULLY], EV_INT_effects, EF_NODRAW);
}

BullyTick(const Float:player[3])
{
    if (g_npcDown[NPC_BULLY]) return;
    if (!g_bullyActive) {
        g_bullyWait -= TICK;
        if (g_bullyWait > 0.0) return;
        // 恶霸只能挑离玩家至少 20 米的走廊点。
        new chosen = -1, startIndex = random_num(0, HALL_TARGETS - 1);
        for (new i = 0; i < HALL_TARGETS; i++) {
            new hall = (startIndex + i) % HALL_TARGETS;
            if (get_distance_f(player, g_hallTargets[hall]) >= 20.0 * ORIGINAL_SCALE) {
                chosen = hall;
                break;
            }
        }
        if (chosen < 0) {
            g_bullyWait = 1.0;
            return;
        }
        ActivateBully(g_hallTargets[chosen]);
    }

    new Float:origin[3];
    pev(g_npc[NPC_BULLY], pev_origin, origin);
    g_bullyActiveTime += TICK;
    g_bullyGuilt = floatmax(0.0, g_bullyGuilt - TICK);
    if (g_bullyActiveTime >= 180.0 && get_distance_f(origin, player) >= 120.0 * ORIGINAL_SCALE) {
        ResetBully();
        return;
    }
    new bool:seesPlayer = get_distance_f(origin, player) <= 30.0 * ORIGINAL_SCALE && ClearSight(origin, player);
    if (seesPlayer) {
        if (!g_bullySpoken) {
            NpcAudio(NPC_BULLY, random_num(0, 1) ? NA_B_TAUNT1 : NA_B_TAUNT2);
            g_bullySpoken = true;
        }
        g_bullyGuilt = 10.0;
    }

    new bool:touching = seesPlayer && NpcPlayerOverlap(NPC_BULLY, origin, player);
    if (touching) {
        new occupied[3], count;
        for (new slot = 0; slot < 3; slot++) if (OriginalItemInSlot(slot) != 0) occupied[count++] = slot;
        if (!count) {
            // 口袋空空也得绕路。只在刚碰到时喊一句，别每帧都复读。
            if (!g_bullyTouching) NpcAudio(NPC_BULLY, NA_B_NOITEMS, true);
        } else {
            // 原版 RoundToInt(Random.Range(0,2)) 让中间那格的概率是两边各自的两倍。值钱的别放中间。
            new slot = floatround(random_float(0.0, 2.0));
            for (new tries = 0; tries < 32 && !OriginalItemInSlot(slot); tries++)
                slot = floatround(random_float(0.0, 2.0));
            if (!OriginalItemInSlot(slot)) slot = occupied[random_num(0, count - 1)];
            LoseOriginalItem(slot);
            NpcAudio(NPC_BULLY, random_num(0, 1) ? NA_B_THANK1 : NA_B_THANK2, true);
            ResetBully();
            return;
        }
    }
    g_bullyTouching = touching;
}

CraftersGiveLocation(const Float:goal[3], bool:flee)
{
    if (g_craftersAngry || g_craftersGone) return;
    CopyVec(goal, g_npcGoal[NPC_CRAFTERS]);
    g_npcGoal[NPC_CRAFTERS][2] = 37.0;
    g_npcRoute[NPC_CRAFTERS] = 0.0;
    if (flee) g_craftersForceShow = 3.0;
}

bool:PointInOriginalBounds(const Float:p[3], const Float:mins[3], const Float:maxs[3])
{
    return p[0] >= mins[0] && p[0] <= maxs[0] && p[1] >= mins[1] && p[1] <= maxs[1]
        && p[2] >= mins[2] && p[2] <= maxs[2];
}

bool:PlayerSeesCrafters(const Float:origin[3])
{
    new Float:eye[3], Float:view[3], Float:angles[3], Float:viewForward[3], Float:delta[3], Float:fov;
    pev(g_player, pev_origin, eye);
    pev(g_player, pev_view_ofs, view);
    for (new i = 0; i < 3; i++) eye[i] += view[i];
    pev(g_player, pev_v_angle, angles);
    angle_vector(angles, ANGLEVECTOR_FORWARD, viewForward);
    delta[0] = origin[0] - eye[0];
    delta[1] = origin[1] - eye[1];
    delta[2] = origin[2] + g_npcArtOffset[NPC_CRAFTERS] - eye[2];
    new Float:length = vector_length(delta);
    if (length < 0.1) return true;
    pev(g_player, pev_fov, fov);
    if (fov <= 0.0) fov = 90.0;
    new Float:dot = (delta[0] * viewForward[0] + delta[1] * viewForward[1] + delta[2] * viewForward[2]) / length;
    // 用视野夹角和遮挡检测代替 Unity 的 Renderer.isVisible。
    return dot >= floatcos(fov * 0.5, degrees) && SchoolSeesPlayer(eye, origin);
}

CraftersTick(const Float:player[3], Float:now)
{
    if (g_npcDown[NPC_CRAFTERS] || g_craftersGone) return;
    new trigger = -1;
    for (new i = 0; i < CRAFTERS_TRIGGERS; i++) {
        if (PointInOriginalBounds(player, g_craftersTriggerMin[i], g_craftersTriggerMax[i])) {
            trigger = i;
            break;
        }
    }
    if (trigger != g_craftersTrigger) {
        if (g_craftersTrigger >= 0) CraftersGiveLocation(g_craftersFlee[g_craftersTrigger], true);
        if (trigger >= 0) CraftersGiveLocation(g_craftersGo[trigger], false);
        g_craftersTrigger = trigger;
    }

    new Float:origin[3];
    pev(g_npc[NPC_CRAFTERS], pev_origin, origin);
    g_craftersForceShow = floatmax(0.0, g_craftersForceShow - TICK);
    if (!g_craftersAngry) {
        g_craftersVisible = (get_distance_f(origin, g_npcGoal[NPC_CRAFTERS]) <= 20.0 * ORIGINAL_SCALE
            && get_distance_f(origin, player) >= 60.0 * ORIGINAL_SCALE) || g_craftersForceShow > 0.0;
        entity_set_int(g_npcArt[NPC_CRAFTERS], EV_INT_effects, g_craftersVisible ? 0 : EF_NODRAW);
        if (g_collected >= 7 && g_craftersVisible && PlayerSeesCrafters(origin))
            g_craftersAnger += TICK;
        else g_craftersAnger = floatmax(0.0, g_craftersAnger - TICK);
        if (g_craftersAnger >= 1.0) {
            g_craftersAngry = true;
            g_craftersVisible = true;
            entity_set_int(g_npcArt[NPC_CRAFTERS], EV_INT_effects, 0);
            entity_set_float(g_npcArt[NPC_CRAFTERS], EV_FL_frame, 1.0);
            NpcAudio(NPC_CRAFTERS, NA_CFT_INTRO);
            g_npcAudioCool[NPC_CRAFTERS] = now + g_craftersIntroSeconds;
        }
    }

    if (g_craftersAngry) {
        CopyVec(player, g_npcGoal[NPC_CRAFTERS]);
        g_npcGoal[NPC_CRAFTERS][2] = 37.0;
        g_craftersSpeed += 60.0 * ORIGINAL_SCALE * TICK;
        if (now >= g_npcAudioCool[NPC_CRAFTERS]) {
            NpcAudio(NPC_CRAFTERS, NA_CFT_LOOP);
            g_npcAudioCool[NPC_CRAFTERS] = now + g_craftersLoopSeconds;
        }
        if (NpcPlayerOverlap(NPC_CRAFTERS, origin, player) && ClearSight(origin, player)) {
            CraftersCatchPlayer();
            return;
        }
    }

    NpcMove(NPC_CRAFTERS, g_craftersSpeed, now);
    new Float:moved[3];
    pev(g_npc[NPC_CRAFTERS], pev_origin, moved);
    if (g_craftersAngry && NpcSweptPlayerContact(NPC_CRAFTERS, origin, moved, player)) CraftersCatchPlayer();
}

CraftersCatchPlayer()
{
    StopRope();
    g_pushSource = -1;
    g_pushUntil = 0.0;
    new Float:teleport[3] = { 0.0, -1088.0, 37.0 };
    new Float:baldi[3] = { 0.0, -512.0, 37.0 }, Float:angles[3] = { 0.0, 90.0, 0.0 };
    entity_set_origin(g_player, teleport);
    set_pev(g_player, pev_velocity, g_zero);
    set_pev(g_player, pev_angles, angles);
    set_pev(g_player, pev_v_angle, angles);
    set_pev(g_player, pev_fixangle, 1);
    if (!g_teacherDown) {
        entity_set_origin(g_teacher, baldi);
        UpdateArt(baldi, 4.0);
        g_nextRoute = 0.0;
    }
    g_craftersGone = true;
    entity_set_int(g_npcArt[NPC_CRAFTERS], EV_INT_effects, EF_NODRAW);
}

QueuePrincipalVoice(sound)
{
    if (g_principalQueueCount < sizeof g_principalQueue) g_principalQueue[g_principalQueueCount++] = sound;
}

PrincipalVoiceTick(Float:now)
{
    if (!g_principalQueueCount || now < g_npcVoiceUntil[NPC_PRINCIPAL]) return;
    new sound = g_principalQueue[0];
    for (new i = 1; i < g_principalQueueCount; i++) g_principalQueue[i - 1] = g_principalQueue[i];
    g_principalQueueCount--;
    NpcAudio(NPC_PRINCIPAL, sound);
}

PrizeWander(Float:now)
{
    PickNpcWander(NPC_PRIZE);
    g_prizeHugAnnounced = false;
    if (now >= g_npcVoiceUntil[NPC_PRIZE] && g_prizeTargetCool <= 0.0 && floatround(random_float(0.0, 9.0)) == 0)
        NpcAudio(NPC_PRIZE, random_num(0, 1) ? NA_PRIZE_RANDOM1 : NA_PRIZE_RANDOM2);
    g_prizeTargetCool = 1.0;
}

bool:NpcPlayerOverlap(npc, const Float:origin[3], const Float:player[3])
{
    new index = npc + 1;
    new Float:halfHeight = (pev(g_player, pev_flags) & FL_DUCKING) ? 18.0 : 36.0;
    if (origin[2] + g_actorTriggerMax[index][2] < player[2] - halfHeight
        || origin[2] + g_actorTriggerMin[index][2] > player[2] + halfHeight) return false;
    new Float:dx, Float:dy;
    // First Prize 和恶霸是方盒，取盒里最近的一点量距离。其余角色按圆心距算。
    if (npc == NPC_PRIZE || npc == NPC_BULLY) {
        dx = player[0] - floatclamp(player[0],
            origin[0] + g_actorTriggerMin[index][0], origin[0] + g_actorTriggerMax[index][0]);
        dy = player[1] - floatclamp(player[1],
            origin[1] + g_actorTriggerMin[index][1], origin[1] + g_actorTriggerMax[index][1]);
        return dx * dx + dy * dy <= PLAYER_TRIGGER_RADIUS * PLAYER_TRIGGER_RADIUS;
    }
    dx = player[0] - origin[0];
    dy = player[1] - origin[1];
    new Float:radius = (g_actorTriggerMax[index][0] - g_actorTriggerMin[index][0]) * 0.5 + PLAYER_TRIGGER_RADIUS;
    return dx * dx + dy * dy <= radius * radius;
}

bool:NpcSweptPlayerContact(npc, const Float:previous[3], const Float:current[3], const Float:player[3])
{
    // 袜子越追越快。只看每个 TICK 的起点和终点，可能一步就从玩家身上跨过去。
    // 沿这段路找离玩家最近的位置，再测接触和遮挡，补上两次采样间的接触。
    new Float:dx = current[0] - previous[0], Float:dy = current[1] - previous[1];
    new Float:lengthSquared = dx * dx + dy * dy;
    new Float:along = lengthSquared > 0.01
        ? ((player[0] - previous[0]) * dx + (player[1] - previous[1]) * dy) / lengthSquared : 0.0;
    along = floatclamp(along, 0.0, 1.0);
    new Float:contact[3];
    for (new i = 0; i < 3; i++) contact[i] = previous[i] + (current[i] - previous[i]) * along;
    return NpcPlayerOverlap(npc, contact, player) && ClearSight(contact, player);
}

// 这组测试用实际安装的 BSP、Ham 回调和 NPC 的碰撞盒。
TestNpcGunplay()
{
    StartRun(g_player);
    ActivateSpoop();
    new Float:from[3] = { 0.0, -1536.0, 37.0 }, Float:goal[3] = { 0.0, -1344.0, 37.0 };
    new Float:actual[3], Float:now = BaldiNow();
    new Float:edge[3] = { 0.0, -1500.0, 37.0 };
    TestCheck(!NpcPlayerOverlap(-1, from, edge) && NpcPlayerOverlap(NPC_PRINCIPAL, from, edge),
        "baldi_and_principal_have_different_original_trigger_radii");
    edge[1] = -1501.0;
    TestCheck(NpcPlayerOverlap(-1, from, edge), "baldi_original_controller_reaches_35_units");
    edge[1] = -1485.0;
    TestCheck(NpcPlayerOverlap(NPC_PLAYTIME, from, edge), "playtime_original_controller_reaches_51_units");
    edge[1] = -1484.0;
    TestCheck(!NpcPlayerOverlap(NPC_PLAYTIME, from, edge), "playtime_original_controller_excludes_52_units");

    new Float:nearDoor[3] = { 0.0, -1496.0, 37.0 }, Float:farDoor[3] = { 0.0, -1448.0, 37.0 };
    TestCheck(NpcPlayerOverlap(NPC_PRINCIPAL, nearDoor, farDoor) &&
        !NpcSweptPlayerContact(NPC_PRINCIPAL, nearDoor, nearDoor, farDoor) &&
        !NpcSweptPlayerContact(NPC_PLAYTIME, nearDoor, nearDoor, farDoor),
        "closed_gate_blocks_overlapping_npc_contact");
    edge[1] = -1496.0;
    entity_set_origin(g_player, edge);
    entity_set_origin(g_npc[NPC_PLAYTIME], from);
    g_playTouching = true;
    g_playCool = 0.0;
    PlaytimeTick(edge, now);
    TestCheck(!g_rope, "playtime_cooldown_expiry_requires_reentry");
    g_playTouching = false;
    PlaytimeTick(edge, now);
    TestCheck(g_rope, "playtime_new_trigger_entry_after_cooldown");
    StopRope();

    new Float:slow[3] = { 0.0, -1535.0, 37.0 };
    entity_set_origin(g_npc[NPC_PRIZE], slow);
    set_pev(g_player, pev_velocity, g_zero);
    NpcPush(NPC_PRIZE, from, edge, now);
    pev(g_player, pev_velocity, actual);
    TestCheck(vector_length(actual) < 0.01, "first_prize_wall_slowdown_releases_player");

    entity_set_origin(g_player, goal);
    entity_set_origin(g_npc[NPC_PRINCIPAL], from);
    g_principalAngry = true;
    g_npcRoute[NPC_PRINCIPAL] = 0.0;
    // 第二本之前，玩家依旧过不了 7395 号门。
    TestCheck(!ClearRoute(from, goal), "principal_gate_blocks_player_before_chase");
    for (new step = 0; step < 5; step++) PrincipalTick(goal, now + float(step) * TICK);
    pev(g_npc[NPC_PRINCIPAL], pev_origin, actual);
    TestCheck(actual[1] > -1450.0 && g_detention == 0.0 && !ClearRoute(from, goal),
        "principal_crosses_locked_gate_without_unlocking_or_remote_detention");
    for (new step = 5; step < 10 && !g_detentions; step++) PrincipalTick(goal, now + float(step) * TICK);
    TestCheck(g_detention > 0.0 && g_detentions == 1, "principal_detains_after_crossing_locked_gate");

    StartRun(g_player);
    ActivateSpoop();
    g_npcsStarted = true;
    from[1] = -1100.0;
    goal[1] = -900.0;
    entity_set_origin(g_player, from);
    new Float:target[3] = { 0.0, -1000.0, 37.0 }, Float:direction[3] = { 0.0, 1.0, 0.0 };
    new trace = create_tr2();
    NpcShotBegin();
    TestCheck(pev(g_npc[NPC_CRAFTERS], pev_solid) == SOLID_NOT && pev(g_npc[NPC_BULLY], pev_solid) == SOLID_NOT,
        "hidden_npcs_do_not_block_shots");
    NpcShotEnd();
    from[2] = goal[2] = 64.0;
    for (new i = 0; i < NPC_COUNT; i++) {
        new ent = g_npc[i];
        entity_set_origin(ent, target);
        entity_set_int(g_npcArt[i], EV_INT_effects, 0);
        UpdateNpcArt(i);
        if (i == NPC_PRINCIPAL) {
            g_principalAngry = true;
            g_detention = 15.0;
            DoorsLockOffice(15.0);
        }
        if (i == NPC_PLAYTIME) g_rope = true;
        if (i == NPC_SWEEP || i == NPC_PRIZE) {
            g_pushSource = i;
            g_pushUntil = BaldiNow() + 1.0;
        }
        if (i == NPC_BULLY) {
            g_bullyActive = true;
            NpcSetSolid(ent, SOLID_BBOX);
        }
        if (i == NPC_CRAFTERS) {
            g_craftersVisible = true;
            g_craftersAngry = true;
        }
        NpcShotBegin();
        engfunc(EngFunc_TraceLine, from, goal, DONT_IGNORE_MONSTERS, g_player, trace);
        new bool:hit = get_tr2(trace, TR_pHit) == ent;
        ExecuteHamB(Ham_TraceAttack, ent, g_player, 30.0, direction, trace, DMG_BULLET);
        NpcShotEnd();
        new bool:collisionReset = pev(ent, pev_solid) == (i == NPC_BULLY ? SOLID_BBOX : SOLID_NOT);
        new bool:hitOnce = !g_npcDown[i] && floatabs(g_npcDamage[i] - 30.0) < 0.01;
        NpcShotBegin();
        for (new j = 1; j < 20; j++) ExecuteHamB(Ham_TraceAttack, ent, g_player, 30.0, direction, trace, DMG_BULLET);
        NpcShotEnd();
        new name[64];
        formatex(name, charsmax(name), "npc_%d_eye_level_hit_once_knockdown_and_no_collision", i);
        TestCheck(hit && collisionReset && hitOnce && g_npcDown[i] && pev(ent, pev_solid) == SOLID_NOT &&
            !(pev(g_npcArt[i], pev_effects) & EF_NODRAW), name);
    }
    free_tr2(trace);
    TestCheck(!g_principalAngry && !g_principalQueueCount && g_detention <= 0.0 &&
        !DoorIsLocked(find_ent_by_tname(0, "original_door_9169")), "downed_principal_releases_detention_and_office");
    TestCheck(!g_rope && !g_bullyActive && !g_craftersAngry && g_pushUntil <= BaldiNow(),
        "downed_npcs_cancel_rope_push_theft_and_teleport");

    entity_set_origin(g_player, target);
    g_bullyWait = 0.0;
    NpcsTick(target, BaldiNow());
    new bool:allStill = true;
    NpcShotBegin();
    for (new i = 0; i < NPC_COUNT; i++) {
        pev(g_npc[i], pev_origin, actual);
        if (get_distance_f(target, actual) > 0.1 || pev(g_npc[i], pev_solid) != SOLID_NOT) allStill = false;
    }
    NpcShotEnd();
    pev(g_player, pev_origin, actual);
    TestCheck(allStill && get_distance_f(actual, target) < 0.1 && !g_rope && !g_bullyActive && g_detention <= 0.0,
        "downed_npcs_stay_inert_on_player_contact_and_subsequent_fire");

    // 传入平时用的游戏时钟，直接试复活前后那几帧，省得干等半分钟。
    now = BaldiNow();
    new bool:allDown = true;
    for (new i = 0; i < NPC_COUNT; i++)
        if (floatabs(g_npcReviveAt[i] - now - 30.0) > 0.01) allDown = false;
    NpcsTick(target, now + 29.9);
    for (new i = 0; i < NPC_COUNT; i++) if (!g_npcDown[i]) allDown = false;
    TestCheck(allDown, "six_npcs_remain_down_for_thirty_game_seconds");
    g_npcReviveAt[NPC_CRAFTERS] += 1.0;
    NpcsTick(target, now + 30.0);
    TestCheck(!g_npcDown[NPC_PRINCIPAL] && g_npcDown[NPC_CRAFTERS],
        "npc_revival_deadlines_are_independent");
    pev(g_npc[NPC_BULLY], pev_origin, actual);
    TestCheck(g_bullyActive && pev(g_npc[NPC_BULLY], pev_solid) == SOLID_BBOX &&
        !NpcPlayerOverlap(NPC_BULLY, actual, target) && !g_bullyTouching && !g_rope && !g_detentions,
        "revived_bully_blocks_without_trapping_player_or_triggering_immediate_punishment");
    NpcsTick(target, now + 31.0);
    new bool:standing = true;
    for (new i = 0; i < NPC_COUNT; i++) {
        new model[96], Float:angles[3];
        pev(g_npcArt[i], pev_model, model, charsmax(model));
        pev(g_npcArt[i], pev_angles, angles);
        if (g_npcDown[i] || g_npcDamage[i] > 0.0 || g_npcReviveAt[i] > 0.0 || !equal(model, g_npcModel[i]) ||
            vector_length(angles) > 0.01 || (pev(g_npcArt[i], pev_effects) & EF_NODRAW)) standing = false;
    }
    TestCheck(standing && g_craftersVisible && !g_craftersGone && !g_craftersAngry,
        "all_six_npcs_recover_standing_models_and_new_health_including_crafters");
    HitNpc(g_npc[NPC_PRINCIPAL], g_player, ACTOR_KO_DAMAGE);
    TestCheck(g_npcDown[NPC_PRINCIPAL] && g_npcReviveAt[NPC_PRINCIPAL] > now,
        "revived_principal_can_be_knocked_down_again");

    StartRun(g_player);
    new bool:reset = true;
    for (new i = 0; i < NPC_COUNT; i++)
        if (g_npcDown[i] || g_npcDamage[i] > 0.0 || g_npcReviveAt[i] > 0.0) reset = false;
    TestCheck(reset, "restart_restores_all_six_npcs");
}
