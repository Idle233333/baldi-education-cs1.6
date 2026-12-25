// Classic 1.4.3 跑在 Xash / CS 1.6 上。开枪、换弹、后坐力和切枪都交给 CS。
// 这里串起学校场景、答题、菜单、道具和 NPC。资源出处和已知差异见
// 仓库根目录的 README.md 与 THIRD_PARTY.md。
#include <amxmodx>
#include <engine>
#include <fakemeta>
#include <fun>
#include <cstrike>
#include <hamsandwich>

#define BOOKS 7
#define EXITS 4
#define MAX_NODES 1024
#define MAX_LINKS 8
#define TASK_JOIN 100
#define TASK_SPAWN 200
#define TASK_RESTART 300
#define TASK_GEAR 400
#define TASK_HUD 500
#define TASK_DIAGNOSTIC 600
#define TEACHER_CLASS "baldi_original_actor"
#define ART_CLASS "baldi_original_art"
#define BOOK_CLASS "baldi_original_book"
#define TICK 0.05
#define INF 9999999.0
#define ACTOR_KO_DAMAGE 600.0
#define ACTOR_REVIVE_SECONDS 30.0
#define BALDI_MODEL "sprites/baldi_original/baldi.spr"

enum { STATE_WAITING, STATE_PLAYING, STATE_LOST, STATE_WON };
enum { SND_INTRO, SND_SLAP, SND_CORRECT, SND_ALL, SND_CAUGHT, SOUNDS };
new const g_sound[SOUNDS][] = {
    "baldi_original/intro.wav", "baldi_original/slap.wav",
    "baldi_original/correct.wav", "baldi_original/all_notebooks.wav",
    "baldi_original/caught.wav"
};
new const g_colors[BOOKS][] = { "black", "green", "cyan", "red", "yellow", "salmon", "blue" };
new const Float:g_zero[3] = { 0.0, 0.0, 0.0 };
new bool:g_enabled, bool:g_aggressive, bool:g_soundPresent[SOUNDS];
new g_player, g_teacher, g_art, g_state, g_collected, g_mistakes, g_exitCount;
new g_books[BOOKS], g_bookModels[BOOKS][96];
new bool:g_taken[BOOKS], bool:g_exitReached[EXITS];
new g_question = -1, g_correct, g_problem;
new g_primary = CSW_AK47, g_secondary = CSW_USP;
new Float:g_started, Float:g_stunned, Float:g_nextRoute;
new bool:g_teacherDown, Float:g_teacherDamage, g_shotWeapon;
new Float:g_teacherReviveAt;

// 下面四张表共用槽位，下标 0 留空。g_gearHits 里 AWP 对应的 1 就是一枪放倒。
// g_gearReserve 管练习装和补弹，买枪花多少钱归 CS 管。
new const g_guns[][] = {
    "", "weapon_ak47", "weapon_awp", "weapon_m4a1", "weapon_mp5navy",
    "weapon_p90", "weapon_m3", "weapon_aug", "weapon_usp", "weapon_deagle",
    "weapon_glock18", "weapon_p228", "weapon_fiveseven", "weapon_xm1014", "weapon_tmp", "weapon_ump45",
    "weapon_famas", "weapon_scout", "weapon_sg550", "weapon_m249", "weapon_galil",
    "weapon_mac10", "weapon_elite", "weapon_sg552", "weapon_g3sg1"
};
new const g_gearId[] = {
    0, CSW_AK47, CSW_AWP, CSW_M4A1, CSW_MP5NAVY, CSW_P90, CSW_M3, CSW_AUG, CSW_USP, CSW_DEAGLE,
    CSW_GLOCK18, CSW_P228, CSW_FIVESEVEN, CSW_XM1014, CSW_TMP, CSW_UMP45,
    CSW_FAMAS, CSW_SCOUT, CSW_SG550, CSW_M249, CSW_GALIL, CSW_MAC10, CSW_ELITE, CSW_SG552, CSW_G3SG1
};
new const g_gearReserve[] = {
    0, 90, 30, 90, 120, 100, 32, 90, 100, 35,
    120, 52, 100, 32, 120, 100,
    90, 90, 90, 200, 90, 100, 120, 90, 90
};
new const g_gearHits[] = {
    0, 20, 1, 20, 24, 25, 4, 20, 10, 5,
    14, 10, 14, 5, 24, 20,
    20, 3, 6, 30, 20, 22, 16, 20, 5
};

new Float:g_nextSlap, Float:g_slapStart, Float:g_moveUntil, Float:g_nextHear, Float:g_nextDoor;
new Float:g_target[3], Float:g_lastKnown[3];
new Float:g_spawn[3], Float:g_spawnYaw, Float:g_baldiSpawn[3];
new Float:g_baldiScale, Float:g_artOffset;
new Float:g_bookPos[BOOKS][3], Float:g_bookScale[BOOKS], Float:g_exitPos[EXITS][3];
new Float:g_nodes[MAX_NODES][3];
new g_links[MAX_NODES][MAX_LINKS], g_linkCount[MAX_NODES], g_nodeCount;
new Float:g_cost[MAX_NODES];
new g_prev[MAX_NODES], bool:g_done[MAX_NODES];
new Float:g_anger, Float:g_tempAnger;
new g_heap[MAX_NODES], g_heapPos[MAX_NODES], g_heapSize;
new Float:g_heapKey[MAX_NODES];
enum { SCENE_SCHOOL, SCENE_SECRET, SCENE_TESTROOM };
new g_scene, g_destination, g_mode;
new bool:g_flipped, bool:g_testRare;

#include "baldi_npcs.inc"
#include "baldi_items.inc"
#include "baldi_doors.inc"
#include "baldi_finale.inc"
#include "baldi_flow.inc"
#include "baldi_bonus.inc"
new bool:g_testRunning;
#include "baldi_gear.inc"
#include "baldi_selftest.inc"

public plugin_precache()
{
    new map[32];
    get_mapname(map, charsmax(map));
    if (equal(map, "baldi_secret")) g_scene = SCENE_SECRET;
    if (equal(map, "baldi_testroom")) g_scene = SCENE_TESTROOM;
    g_enabled = bool:(g_scene || equal(map, "baldi_original"));
    if (!g_enabled) return;
    if (g_scene) {
        BonusPrecache();
        return;
    }
    if (!LoadScene()) {
        set_fail_state("Missing/invalid maps/baldi_original.bnav; inspect AMXX log");
        return;
    }
    if (!file_exists("sprites/baldi_original/baldi.spr")) {
        set_fail_state("Missing original Baldi sprite: sprites/baldi_original/baldi.spr");
        return;
    }
    precache_model(BALDI_MODEL);
    new pose[96];
    DownModel(BALDI_MODEL, pose, charsmax(pose));
    precache_model(pose);
    for (new i = 0; i < NPC_COUNT; i++) {
        DownModel(g_npcModel[i], pose, charsmax(pose));
        precache_model(pose);
    }
    for (new i = 0; i < BOOKS; i++) {
        if (!file_exists(g_bookModels[i])) {
            log_amx("Missing original notebook asset: %s", g_bookModels[i]);
            set_fail_state("Missing original notebook colour; no substitute asset is used");
            return;
        }
        precache_model(g_bookModels[i]);
    }
    PrecacheNpcs();
    PrecacheItems();
    PrecacheDoors();
    PrecacheFlow();
    new soundPath[128];
    for (new i = 0; i < SOUNDS; i++) {
        formatex(soundPath, charsmax(soundPath), "sound/%s", g_sound[i]);
        g_soundPresent[i] = bool:file_exists(soundPath);
        if (g_soundPresent[i]) precache_sound(g_sound[i]);
        else log_amx("Original audio unavailable; playback omitted: %s", soundPath);
    }
}

public plugin_init()
{
    register_plugin("Baldi Original Scene Adapter", "0.9.2", "baldi-education-cs1.6");
    if (!g_enabled) return;
    register_clcmd("say /restart", "CmdRestart");
    register_clcmd("say /help", "CmdHelp");
    if (!g_scene) {
        register_clcmd("say /awp", "CmdAWP");
        register_clcmd("say /ak47", "CmdAK47");
        register_clcmd("say /ammo", "CmdAmmo");
        register_clcmd("baldi_awp", "CmdAWP");
        register_clcmd("baldi_ak47", "CmdAK47");
        register_clcmd("baldi_ammo", "CmdAmmo");
        register_forward(FM_EmitSound, "SchoolUtilitySound");
        register_concmd("baldi_status", "CmdStatus");
    }
    register_clcmd("baldi_restart", "CmdRestart");
    register_clcmd("buy", "SchoolBuyCommand");
    register_clcmd("buyequip", "SchoolBuyCommand");
    register_clcmd("menuselect", "SchoolMenuSelect");
    register_forward(FM_PlayerPreThink, "PlayerPreThink");
    RegisterHam(Ham_Spawn, "player", "PlayerSpawned", 1);
    RegisterHam(Ham_Killed, "player", "PlayerKilled", 1);
    RegisterHam(Ham_TraceAttack, "info_target", "TeacherTraceAttack");
    RegisterHam(Ham_TakeDamage, "info_target", "TeacherTakeDamage");
    for (new i = 1; !g_scene && i < sizeof g_guns; i++) {
        RegisterHam(Ham_Weapon_PrimaryAttack, g_guns[i], "SchoolShotBegin");
        RegisterHam(Ham_Weapon_PrimaryAttack, g_guns[i], "SchoolShotEnd", 1);
    }
    register_think(TEACHER_CLASS, "TeacherThink");
    register_event("HLTV", "NewRound", "a", "1=0", "2=0");
    register_message(get_user_msgid("ShowMenu"), "JoinTextMenu");
    register_message(get_user_msgid("VGUIMenu"), "JoinVguiMenu");
    register_message(get_user_msgid("HideWeapon"), "HideOriginalCSWidgets");
    InitNpcs();
    InitFlow();
    if (g_scene) {
        InitBonus();
        return;
    }
    InitItems();
    InitDoors();
    InitOuterDoors();
}

public plugin_cfg()
{
    if (!g_enabled) return;
    // Xash 的 CS 多人规则得开两个名额。一个 CT 就够了，
    // 真给巴迪分个 T 队，CS 就要替我们判胜负了。
    set_cvar_num("mp_autoteambalance", 0);
    set_cvar_num("mp_limitteams", 0);
    set_cvar_num("mp_freezetime", 0);
    set_cvar_float("mp_roundtime", 9.0);
    set_cvar_num("mp_timelimit", 0);
    set_cvar_num("mp_friendlyfire", 0);
    set_cvar_num("mp_fadetoblack", 0);
    set_cvar_num("mp_flashlight", 1);
    // 1 毫秒就记一次，TeacherThink 能刷满屏。超过 10 毫秒再看。
    if (cvar_exists("amx_perflog_ms")) set_cvar_float("amx_perflog_ms", 10.0);
    if (cvar_exists("gl_overbright")) {
        set_cvar_num("gl_overbright", 0);
        log_amx("BALDI_LIGHT gl_overbright=%d", get_cvar_num("gl_overbright"));
    }
    if (cvar_exists("mp_round_infinite")) set_cvar_num("mp_round_infinite", 1);
    if (!g_scene) {
        set_cvar_num("mp_buy_anywhere", 1);
        set_cvar_float("mp_buytime", -1.0);
    }
}

public client_putinserver(id)
{
    if (!g_enabled || is_user_bot(id) || is_user_hltv(id)) return;
    if (!g_player) {
        g_player = id;
        if (!g_scene) set_user_info(id, "_vgui_menus", "0");
        set_task(2.0, "AutoJoin", TASK_JOIN + id);
    } else server_cmd("kick #%d ^"This offline school permits one human player.^"", get_user_userid(id));
}

public client_disconnected(id, bool:drop, message[], maxlen)
{
    if (!g_enabled) return;
    remove_task(TASK_JOIN + id);
    remove_task(TASK_SPAWN + id);
    remove_task(TASK_RESTART + id);
    remove_task(TASK_GEAR + id);
    remove_task(TASK_DIAGNOSTIC + id);
    if (id != g_player) return;
    remove_task(TASK_BONUS_READY);
    for (new task = 750; task <= 770; task++) remove_task(task);
    if (g_testPackHook) {
        unregister_forward(FM_AddToFullPack, g_testPackHook, 1);
        g_testPackHook = 0;
    }
    g_testRunning = false;
    g_testWalking = false;
    CloseQuestion();
    g_player = 0;
    g_state = STATE_WAITING;
    if (!g_scene) ClearEntities();
}

public AutoJoin(task)
{
    new id = task - TASK_JOIN;
    if (!is_user_connected(id) || id != g_player || g_state == STATE_LOST) return;
    if (is_user_alive(id) && cs_get_user_team(id) == CS_TEAM_CT) return;
    engclient_cmd(id, "jointeam", "2");
    engclient_cmd(id, "joinclass", "1");
    remove_task(TASK_SPAWN + id);
    set_task(1.0, "EnsureSpawn", TASK_SPAWN + id);
}

// AutoJoin 已经用 jointeam 和 joinclass 选过模型了。这里补入队时留着 CS_NORESET，
// 否则 AMXX 刷模型会去找 HLDS 的 svs，Xash 里没有这套东西。
public EnsureSpawn(task)
{
    new id = task - TASK_SPAWN;
    if (!is_user_connected(id) || id != g_player || g_state == STATE_LOST) return;
    if (cs_get_user_team(id) != CS_TEAM_CT) cs_set_user_team(id, CS_TEAM_CT, CS_NORESET);
    if (!is_user_alive(id)) ExecuteHamB(Ham_CS_RoundRespawn, id);
}

public PlayerSpawned(id)
{
    if (id != g_player || !is_user_alive(id) || g_state == STATE_LOST || g_state == STATE_WON)
        return HAM_IGNORED;
    remove_task(TASK_RESTART + id);
    StartRun(id);
    return HAM_IGNORED;
}

public NewRound()
{
    if (g_player && is_user_alive(g_player) && g_state != STATE_LOST && g_state != STATE_WON) StartRun(g_player);
}

StartRun(id)
{
    remove_task(TASK_DIAGNOSTIC + id);
    if (g_scene) {
        StartBonus(id);
        remove_task(766);
        set_task(1.0, "TestBonusArrival", 766);
        return;
    }
    // F8 复用当前地图。先关掉上一局的界面，再重置课本、出口和追击。
    CloseSchoolBuy();
    CloseQuestion();
    ClearEntities();
    g_collected = 0;
    g_mistakes = 0;
    g_exitCount = 0;
    g_aggressive = false;
    g_anger = 0.0;
    g_tempAnger = 0.0;
    g_state = STATE_PLAYING;
    ResetFlow();
    ResetSchoolUtility();
    g_started = BaldiNow();
    g_stunned = g_started;
    g_nextSlap = g_started;
    g_moveUntil = 0.0;
    g_slapStart = 0.0;
    g_nextRoute = 0.0;
    g_nextHear = 0.0;
    g_nextDoor = 0.0;
    g_teacherDown = false;
    g_teacherDamage = 0.0;
    g_teacherReviveAt = 0.0;
    g_shotWeapon = 0;

    for (new i = 0; i < BOOKS; i++) g_taken[i] = false;
    for (new i = 0; i < EXITS; i++) g_exitReached[i] = false;

    entity_set_origin(id, g_spawn);
    set_pev(id, pev_velocity, g_zero);
    new Float:angles[3];
    angles[1] = g_spawnYaw;
    set_pev(id, pev_angles, angles);
    set_pev(id, pev_v_angle, angles);
    set_pev(id, pev_fixangle, 1);
    set_pev(id, pev_flags, pev(id, pev_flags) & ~FL_FROZEN);
    set_user_health(id, 100);
    cs_set_user_armor(id, 100, CS_ARMOR_VESTHELM);
    cs_set_user_money(id, max(0, get_cvar_num("mp_startmoney")), 0);
    CopyVec(g_spawn, g_lastKnown);
    SpawnSchool();
    SpawnItems();
    SpawnTutor();

    message_begin(MSG_ONE, get_user_msgid("ScreenFade"), _, id);
    write_short(1);
    write_short(0);
    write_short(0);
    write_byte(0);
    write_byte(0);
    write_byte(0);
    write_byte(0);
    message_end();

    remove_task(TASK_GEAR + id);
    set_task(0.2, "GiveGear", TASK_GEAR + id);
    // 按键在本地 baldi_controls.cfg 里绑。服务端发 bind，Xash 不认。
    SendBaldiHud();
}

public GiveGear(task)
{
    new id = task - TASK_GEAR;
    if (id != g_player || !is_user_alive(id) || g_state != STATE_PLAYING) return;
    strip_user_weapons(id);
    give_item(id, "weapon_knife");
    give_item(id, g_guns[GearIndex(g_secondary)]);
    give_item(id, g_guns[GearIndex(g_primary)]);
    RefillAmmo(id);
    engclient_cmd(id, g_guns[GearIndex(g_primary)]);
    // 还得看余额跳字、弹药和准星，别把 CS 的 HUD 整块关掉。
    message_begin(MSG_ONE, get_user_msgid("HideWeapon"), _, id);
    write_byte(24);
    message_end();
    // 等 UpdateClientData 发完 AmmoX / CurWeapon 再对账，否则 HUD 还停在上一把枪。
    remove_task(TASK_DIAGNOSTIC + id);
    set_task(0.3, "GearDiagnostic", TASK_DIAGNOSTIC + id);
}

public GearDiagnostic(task)
{
    new id = task - TASK_DIAGNOSTIC;
    if (id != g_player || !is_user_alive(id) || g_state != STATE_PLAYING) return;
    DiagnosticSnapshot(id);
    MaybeRunSelftest();
}

public HideOriginalCSWidgets(messageId, destination, receiver)
{
    if (g_enabled && (!receiver || receiver == g_player))
        set_msg_arg_int(1, ARG_BYTE, get_msg_arg_int(1) | (g_scene ? 63 : 24));
    return PLUGIN_CONTINUE;
}

RefillAmmo(id)
{
    new owned = pev(id, pev_weapons);
    for (new i = 1; i < sizeof g_gearId; i++)
        if (owned & (1 << g_gearId[i])) cs_set_user_bpammo(id, g_gearId[i], g_gearReserve[i]);
}

SpawnSchool()
{
    // 巴迪有两个实体。g_teacher 负责判定，g_art 负责出镜，别把碰撞箱也画出来。
    g_teacher = create_entity("info_target");
    g_art = create_entity("info_target");
    if (!g_teacher || !g_art) {
        set_fail_state("Could not create original Baldi entities");
        return;
    }
    entity_set_string(g_teacher, EV_SZ_classname, TEACHER_CLASS);
    entity_set_model(g_teacher, "sprites/baldi_original/baldi.spr");
    new Float:mins[3] = { -16.0, -16.0, -36.0 }, Float:maxs[3] = { 16.0, 16.0, 36.0 };
    maxs[2] = floatmax(36.0, g_artOffset + 128.0 * g_baldiScale);
    entity_set_size(g_teacher, mins, maxs);
    entity_set_origin(g_teacher, g_baldiSpawn);
    entity_set_int(g_teacher, EV_INT_solid, SOLID_NOT);
    entity_set_int(g_teacher, EV_INT_movetype, MOVETYPE_NONE);
    entity_set_int(g_teacher, EV_INT_effects, EF_NODRAW);
    entity_set_float(g_teacher, EV_FL_takedamage, DAMAGE_AIM);
    entity_set_float(g_teacher, EV_FL_health, 100000.0);
    entity_set_float(g_teacher, EV_FL_nextthink, get_gametime() + TICK);
    entity_set_string(g_art, EV_SZ_classname, ART_CLASS);
    entity_set_model(g_art, "sprites/baldi_original/baldi.spr");
    entity_set_int(g_art, EV_INT_solid, SOLID_NOT);
    entity_set_int(g_art, EV_INT_movetype, MOVETYPE_NONE);
    entity_set_float(g_art, EV_FL_scale, g_baldiScale);
    entity_set_int(g_art, EV_INT_rendermode, kRenderTransAlpha);
    entity_set_float(g_art, EV_FL_renderamt, 255.0);
    entity_set_int(g_art, EV_INT_effects, EF_NODRAW);
    UpdateArt(g_baldiSpawn, 0.0);
    SpawnNpcs();
    for (new i = 0; i < BOOKS; i++) SpawnBook(i);
}

UpdateArt(const Float:origin[3], Float:frame)
{
    if (g_teacherDown || !is_valid_ent(g_art)) return;
    new Float:artPos[3];
    CopyVec(origin, artPos);
    artPos[2] += g_artOffset;
    entity_set_origin(g_art, artPos);
    entity_set_float(g_art, EV_FL_frame, frame);
}

ClearEntities()
{
    ClearNpcs();
    ClearItems();
    ClearFlowEntities();
    if (g_teacher > 0 && is_valid_ent(g_teacher)) remove_entity(g_teacher);
    if (g_art > 0 && is_valid_ent(g_art)) remove_entity(g_art);
    g_teacher = 0;
    g_art = 0;
    for (new i = 0; i < BOOKS; i++) {
        if (g_books[i] > 0 && is_valid_ent(g_books[i])) remove_entity(g_books[i]);
        g_books[i] = 0;
    }
}

public PlayerPreThink(id)
{
    if (id != g_player || !is_user_alive(id)) return FMRES_IGNORED;
    if (g_scene) return BonusInput(id);
    new buttons = pev(id, pev_button), previousButtons = pev(id, pev_oldbuttons);
    if (!BaldiCanAct(id)) {
        set_pev(id, pev_button, 0);
        set_pev(id, pev_velocity, g_zero);
        return FMRES_IGNORED;
    }
    ApplyOriginalMovement(id);
    if (g_testRunning && g_testWalking) TestDriveMovement(id);
    new Float:now = BaldiNow();
    // 同一个左键，先捡本子和道具，再试门。用掉这次点击就别顺手开枪。
    if (((buttons & IN_USE) && !(previousButtons & IN_USE)) ||
        ((buttons & IN_ATTACK) && !(previousButtons & IN_ATTACK))) {
        if (TryNotebook(id, true) || TryPickupItem(id)) {
            set_pev(id, pev_button, buttons & ~(IN_ATTACK | IN_ATTACK2 | IN_USE));
            return FMRES_IGNORED;
        }
    }
    if (DoorsPlayerInput(id, buttons, previousButtons)) {
        set_pev(id, pev_button, buttons & ~(IN_ATTACK | IN_ATTACK2 | IN_USE));
        return FMRES_IGNORED;
    }
    if ((buttons & IN_ATTACK) && now >= g_nextHear) {
        HearPlayer();
        g_nextHear = now + 0.3;
    }
    return FMRES_IGNORED;
}

#include "baldi_combat.inc"

public TeacherThink(ent)
{
    if (ent != g_teacher || !is_valid_ent(ent)) return;
    new Float:now = BaldiNow();
    entity_set_float(ent, EV_FL_nextthink, get_gametime() + TICK);
    if (!BaldiCanAct(g_player)) return;
    new Float:player[3], Float:origin[3];
    pev(g_player, pev_origin, player);
    pev(ent, pev_origin, origin);
    CheckExits(player, now);
    if (g_state != STATE_PLAYING) return;
    PlayerMovementTick();
    DoorsTick();
    ItemsTick(player, now);
    NpcsTick(player, now);
    if (g_teacherDown && now >= g_teacherReviveAt) ReviveTeacher(now);
    // 校长能把你送去留堂，扫帚连老师都能扫走。刚才记下的坐标得重读。
    pev(g_player, pev_origin, player);
    pev(ent, pev_origin, origin);
    if (!g_aggressive || g_teacherDown) return;
    if (g_tempAnger > 0.0) g_tempAnger = floatmax(0.0, g_tempAnger - 0.02 * TICK);
    new Float:frame = floatmin(4.0, floatmax(0.0, (now - g_slapStart) / 0.05));
    UpdateArt(origin, frame);
    if (now < g_stunned || ItemsBlocksActor(ent, now) || SchoolDazed(-1, now)) return;
    if (NpcPlayerOverlap(-1, origin, player) && ClearSight(origin, player)) {
        LoseRun(g_player);
        return;
    }

    if (now >= g_nextRoute) {
        if (SchoolSeesPlayer(origin, player)) {
            CopyVec(player, g_lastKnown);
            g_lastKnown[2] = 37.0;
            g_hearPriority = 0.0;
        }
        if (get_distance_f(origin, g_lastKnown) < 30.0) {
            CopyVec(g_allTargets[random_num(0, ALL_TARGETS - 1)], g_lastKnown);
            g_hearPriority = 0.0;
        }
        FindNextWaypoint(origin, g_lastKnown, g_target);
        g_nextRoute = now + 0.4;
    }

    if (now >= g_nextSlap) {
        // 尺子响一下，巴迪只走 0.2 秒。越生气，下一拍就来得越快。
        new Float:anger = floatmax(0.5, g_anger);
        new Float:interval = floatmax(0.05, -3.0 * anger / (anger + 2.0 / 0.65) + 3.0 - g_tempAnger);
        g_nextSlap = now + interval;
        g_slapStart = now;
        g_moveUntil = now + 0.2;
        if (g_soundPresent[SND_SLAP])
            emit_sound(ent, CHAN_BODY, g_sound[SND_SLAP], VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    }

    if (now > g_moveUntil) return;
    if (now >= g_nextDoor) {
        OpenNearbyDoors(origin);
        g_nextDoor = now + 1.0;
    }
    new Float:delta[3], Float:next[3];
    delta[0] = g_target[0] - origin[0];
    delta[1] = g_target[1] - origin[1];
    new Float:length = vector_length(delta);
    if (length < 0.1) return;
    new Float:step = floatmin(length, 75.0 * ORIGINAL_SCALE * TICK);
    next[0] = origin[0] + delta[0] * step / length;
    next[1] = origin[1] + delta[1] * step / length;
    next[2] = 37.0;
    new moveTrace = create_tr2();
    engfunc(EngFunc_TraceHull, origin, next, IGNORE_MONSTERS, HULL_HUMAN, ent, moveTrace);
    new bool:moved = !get_tr2(moveTrace, TR_StartSolid) && !get_tr2(moveTrace, TR_AllSolid);
    if (moved) {
        get_tr2(moveTrace, TR_vecEndPos, next);
        entity_set_origin(ent, next);
        UpdateArt(next, frame);
    }
    free_tr2(moveTrace);
    if (moved && NpcSweptPlayerContact(-1, origin, next, player)) LoseRun(g_player);
}

public PlayerKilled(victim, attacker, shouldgib)
{
    if (victim == g_player && g_state == STATE_PLAYING) LoseRun(victim);
    return HAM_IGNORED;
}

public AutoRestart(task)
{
    new id = task - TASK_RESTART;
    if (id == g_player && is_user_connected(id)) CmdRestart(id);
}

public CmdRestart(id)
{
    if (id != g_player || !is_user_connected(id) || g_state == STATE_LOST || g_state == STATE_WON)
        return PLUGIN_HANDLED;
    remove_task(TASK_RESTART + id);
    if (cs_get_user_team(id) != CS_TEAM_CT) cs_set_user_team(id, CS_TEAM_CT, CS_NORESET);
    if (is_user_alive(id)) StartRun(id); else ExecuteHamB(Ham_CS_RoundRespawn, id);
    return PLUGIN_HANDLED;
}

public CmdAWP(id) { return ChangePrimary(id, CSW_AWP); }
public CmdAK47(id) { return ChangePrimary(id, CSW_AK47); }

ChangePrimary(id, weapon)
{
    if (!BaldiCanAct(id)) return PLUGIN_HANDLED;
    SelectSchoolGear(id, GearIndex(weapon));
    return PLUGIN_HANDLED;
}

public CmdAmmo(id)
{
    if (BaldiCanAct(id)) {
        RefillAmmo(id);
        client_print(id, print_chat, "[Baldi] Backpack ammo restored. Reload normally with R.");
    }
    return PLUGIN_HANDLED;
}

public CmdHelp(id)
{
    client_print(id, print_chat, "[Baldi] WASD move; SHIFT run; E/click doors, notebooks and items; typed answers + Enter.");
    client_print(id, print_chat, "[Baldi] Z/X/C select item; mouse wheel cycles items; F uses it; ESC pauses.");
    client_print(id, print_chat, "[Baldi] B buys at CS prices, 1-4 slots. Free F5/F6 presets, F7 ammo. Each knockout earns $%d.", SCHOOL_REWARD);
    return PLUGIN_HANDLED;
}

bool:LoadScene()
{
    // Unity 导出的坐标小数位很长，Win32 上的 str_to_float 累加小数时会溢出。
    // 用 strtof 读坐标和缩放，免得巴迪一生气就长到天花板上。
    new file = fopen("maps/baldi_original.bnav", "rt");
    if (!file) {
        log_amx("Scene config absent: maps/baldi_original.bnav");
        return false;
    }
    new line[512], fields[9][48], lineNumber, bool:valid = true;
    new bool:spawnSet, bool:baldiSet, bool:artSet, bool:bookSet[BOOKS], bool:exitSet[EXITS], bool:nodeSet[MAX_NODES];
    while (!feof(file)) {
        fgets(file, line, charsmax(line));
        trim(line);
        lineNumber++;
        if (!line[0] || line[0] == '#' || line[0] == ';') continue;
        for (new j = 0; j < 9; j++) fields[j][0] = 0;
        new fieldCount = parse(line,
            fields[0], 47, fields[1], 47, fields[2], 47,
            fields[3], 47, fields[4], 47, fields[5], 47,
            fields[6], 47, fields[7], 47, fields[8], 47);
        if (equal(fields[0], "spawn") && fieldCount == 5) {
            for (new j = 0; j < 3; j++) g_spawn[j] = strtof(fields[j + 1]);
            g_spawnYaw = strtof(fields[4]);
            spawnSet = true;
        } else if (equal(fields[0], "baldi") && fieldCount == 4) {
            for (new j = 0; j < 3; j++) g_baldiSpawn[j] = strtof(fields[j + 1]);
            baldiSet = true;
        } else if (equal(fields[0], "baldi_art") && fieldCount == 3) {
            g_baldiScale = strtof(fields[1]);
            g_artOffset = strtof(fields[2]);
            artSet = g_baldiScale > 0.0 && g_baldiScale <= 4.0;
        } else if (equal(fields[0], "book") && fieldCount == 7) {
            new book = str_to_num(fields[1]), color = -1;
            for (new j = 0; j < BOOKS; j++)
                if (equal(fields[5], g_colors[j])) color = j;
            if (book < 0 || book >= BOOKS || color < 0) {
                valid = false;
                continue;
            }
            if (bookSet[book]) {
                valid = false;
                continue;
            }
            for (new j = 0; j < 3; j++) g_bookPos[book][j] = strtof(fields[j + 2]);
            g_bookScale[book] = strtof(fields[6]);
            if (g_bookScale[book] <= 0.0 || g_bookScale[book] > 4.0) {
                valid = false;
                continue;
            }
            formatex(g_bookModels[book], 95, "sprites/baldi_original/_nb%s.spr", g_colors[color]);
            bookSet[book] = true;
        } else if (equal(fields[0], "exit") && fieldCount == 5) {
            new exitIndex = str_to_num(fields[1]);
            if (exitIndex < 0 || exitIndex >= EXITS || exitSet[exitIndex]) {
                valid = false;
                continue;
            }
            for (new j = 0; j < 3; j++) g_exitPos[exitIndex][j] = strtof(fields[j + 2]);
            exitSet[exitIndex] = true;
        } else if (equal(fields[0], "node") && fieldCount == 5) {
            new node = str_to_num(fields[1]);
            if (node < 0 || node >= MAX_NODES || nodeSet[node]) {
                valid = false;
                continue;
            }
            for (new j = 0; j < 3; j++) g_nodes[node][j] = strtof(fields[j + 2]);
            nodeSet[node] = true;
            if (g_nodeCount <= node) g_nodeCount = node + 1;
        } else if (equal(fields[0], "edge") && fieldCount == 3) {
            new a = str_to_num(fields[1]), b = str_to_num(fields[2]);
            if (a < 0 || a >= MAX_NODES || b < 0 || b >= MAX_NODES || a == b) {
                valid = false;
                continue;
            }
            if (!LinkNodes(a, b)) valid = false;
        } else {
            log_amx("Unknown/invalid scene line %d: %s", lineNumber, line);
            valid = false;
        }
    }
    fclose(file);
    if (!spawnSet || !baldiSet || !artSet || g_nodeCount < 2) valid = false;
    for (new i = 0; i < BOOKS; i++)
        if (!bookSet[i]) valid = false;
    for (new i = 0; i < EXITS; i++)
        if (!exitSet[i]) valid = false;
    for (new i = 0; i < g_nodeCount; i++) {
        if (!nodeSet[i]) valid = false;
        for (new j = 0; j < g_linkCount[i]; j++)
            if (!nodeSet[g_links[i][j]]) valid = false;
    }
    log_amx("Original school scene: %d nodes, %s", g_nodeCount, valid ? "validated" : "INVALID");
    return valid;
}

bool:LinkNodes(a, b)
{
    for (new i = 0; i < g_linkCount[a]; i++)
        if (g_links[a][i] == b) return true;
    if (g_linkCount[a] >= MAX_LINKS || g_linkCount[b] >= MAX_LINKS) return false;
    g_links[a][g_linkCount[a]++] = b;
    g_links[b][g_linkCount[b]++] = a;
    return true;
}

CopyVec(const Float:source[3], Float:dest[3])
{
    dest[0] = source[0];
    dest[1] = source[1];
    dest[2] = source[2];
}

bool:ClearSight(const Float:a[3], const Float:b[3])
{
    new tr = create_tr2();
    engfunc(EngFunc_TraceLine, a, b, IGNORE_MONSTERS, g_teacher, tr);
    new Float:fraction;
    get_tr2(tr, TR_flFraction, fraction);
    new bool:clear = fraction > 0.999 && !get_tr2(tr, TR_StartSolid);
    free_tr2(tr);
    return clear;
}

bool:ClearRoute(const Float:a[3], const Float:b[3])
{
    new tr = create_tr2();
    engfunc(EngFunc_TraceHull, a, b, IGNORE_MONSTERS, HULL_HUMAN, g_teacher, tr);
    new Float:fraction;
    get_tr2(tr, TR_flFraction, fraction);
    new bool:clear = fraction > 0.999 && !get_tr2(tr, TR_StartSolid) && !get_tr2(tr, TR_AllSolid);
    free_tr2(tr);
    return clear;
}

NearestVisibleNode(const Float:pos[3])
{
    // 先挑最近的 12 个路点，再从近到远试碰撞箱。通常试第一个就够了。
    new candidates[12], Float:distances[12];
    for (new i = 0; i < 12; i++) {
        candidates[i] = -1;
        distances[i] = INF;
    }
    for (new i = 0; i < g_nodeCount; i++) {
        new Float:distance = get_distance_f(pos, g_nodes[i]);
        for (new slot = 0; slot < 12; slot++) {
            if (distance >= distances[slot]) continue;
            for (new shift = 11; shift > slot; shift--) {
                candidates[shift] = candidates[shift - 1];
                distances[shift] = distances[shift - 1];
            }
            candidates[slot] = i;
            distances[slot] = distance;
            break;
        }
    }
    for (new i = 0; i < 12; i++)
        if (candidates[i] >= 0 && ClearRoute(pos, g_nodes[candidates[i]])) return candidates[i];
    return -1;
}

FindNextWaypoint(const Float:start[3], const Float:goal[3], Float:result[3])
{
    CopyVec(start, result);
    if (ClearRoute(start, goal)) {
        CopyVec(goal, result);
        return;
    }

    new from = NearestVisibleNode(start), to = NearestVisibleNode(goal);
    if (from < 0 || to < 0) return;
    // A* 每次从小根堆挑路点。找到更短的路就按 g_heapPos 上浮，不用扫遍全校。
    g_heapSize = 0;
    for (new i = 0; i < g_nodeCount; i++) {
        g_cost[i] = INF;
        g_prev[i] = -1;
        g_done[i] = false;
        g_heapPos[i] = -1;
    }
    g_cost[from] = 0.0;
    QueueNode(from, get_distance_f(g_nodes[from], g_nodes[to]));
    while (g_heapSize > 0) {
        new best = PopNode();
        if (best == to) break;
        g_done[best] = true;
        for (new j = 0; j < g_linkCount[best]; j++) {
            new next = g_links[best][j];
            if (g_done[next]) continue;
            new Float:cost = g_cost[best] + get_distance_f(g_nodes[best], g_nodes[next]);
            if (cost < g_cost[next]) {
                g_cost[next] = cost;
                g_prev[next] = best;
                QueueNode(next, cost + get_distance_f(g_nodes[next], g_nodes[to]));
            }
        }
    }

    if (g_cost[to] >= INF) return;
    new firstStep = to;
    while (g_prev[firstStep] >= 0 && g_prev[firstStep] != from) firstStep = g_prev[firstStep];

    // 沿着前驱往回找，选一个从当前位置能直达的最远路点。
    new waypoint = to;
    while (g_prev[waypoint] >= 0 && !ClearRoute(start, g_nodes[waypoint])) waypoint = g_prev[waypoint];
    // 关着的门会挡住下一格。已经站到这一格了就再往门口挪，靠近了才能开门。
    // 真走的时候还会扫一遍碰撞箱，隔壁教室没有穿墙捷径。
    if (waypoint == from && get_distance_f(start, g_nodes[from]) < 32.0) waypoint = firstStep;
    CopyVec(g_nodes[waypoint], result);
}

QueueNode(node, Float:key)
{
    // 堆里每个路点最多一份。已有路点只会拿到更小的 key，往上调即可。
    g_heapKey[node] = key;
    new slot = g_heapPos[node];
    if (slot < 0) {
        slot = g_heapSize++;
        g_heap[slot] = node;
        g_heapPos[node] = slot;
    }
    while (slot > 0) {
        new parent = (slot - 1) / 2;
        if (g_heapKey[g_heap[parent]] <= key) break;
        g_heap[slot] = g_heap[parent];
        g_heapPos[g_heap[slot]] = slot;
        slot = parent;
    }
    g_heap[slot] = node;
    g_heapPos[node] = slot;
}

PopNode()
{
    new nearestNode = g_heap[0], lastNode = g_heap[--g_heapSize], slot = 0;
    g_heapPos[nearestNode] = -1;
    while (slot * 2 + 1 < g_heapSize) {
        new child = slot * 2 + 1;
        if (child + 1 < g_heapSize && g_heapKey[g_heap[child + 1]] < g_heapKey[g_heap[child]]) child++;
        if (g_heapKey[lastNode] <= g_heapKey[g_heap[child]]) break;
        g_heap[slot] = g_heap[child];
        g_heapPos[g_heap[slot]] = slot;
        slot = child;
    }
    if (g_heapSize > 0) {
        g_heap[slot] = lastNode;
        g_heapPos[lastNode] = slot;
    }
    return nearestNode;
}

public CmdStatus(id)
{
    if (g_player && is_user_connected(g_player)) DiagnosticSnapshot(g_player);
    else log_amx("BALDI_STATUS map=baldi_original state=%d player=none nav_nodes=%d", g_state, g_nodeCount);
    if (id > 0 && is_user_connected(id)) client_print(id, print_console, "Baldi status recorded in addons/amxmodx/logs.");
    return PLUGIN_HANDLED;
}

DiagnosticSnapshot(id)
{
    new map[32], weapons[32], count, npcCount;
    new Float:origin[3], Float:view[3];
    get_mapname(map, charsmax(map));
    pev(id, pev_origin, origin);
    pev(id, pev_view_ofs, view);
    for (new i = 0; i < NPC_COUNT; i++)
        if (g_npc[i] > 0 && is_valid_ent(g_npc[i])) npcCount++;
    log_amx("BALDI_STATUS map=%s state=%d alive=%d nav_nodes=%d npc_count=%d npc_active=%d baldi_ent=%d",
        map, g_state, is_user_alive(id), g_nodeCount, npcCount, g_npcsStarted, g_teacher);
    log_amx("BALDI_STATUS player_origin=(%.2f %.2f %.2f) view_ofs=(%.2f %.2f %.2f) eye_z=%.2f stamina=%.1f books=%d exits=%d",
        origin[0], origin[1], origin[2], view[0], view[1], view[2],
        origin[2] + view[2], g_stamina, g_collected, g_exitCount);
    log_amx("BALDI_STATUS inventory=%s/%s/%s bully_active=%d contact=%d", g_itemNames[OriginalItemInSlot(0)],
        g_itemNames[OriginalItemInSlot(1)], g_itemNames[OriginalItemInSlot(2)], g_bullyActive, g_bullyTouching);
    get_user_weapons(id, weapons, count);
    for (new i = 0; i < count; i++) {
        new name[32], clip = -1, reserve = -1, cachedClip, cachedReserve;
        get_weaponname(weapons[i], name, charsmax(name));
        new entity = find_ent_by_owner(-1, name, id);
        // CStrike 通过 gamedata 读 m_iClip / m_rgAmmo，才知道背包里那把枪还剩几发。
        // get_user_ammo 靠消息更新，弹匣只缓存了手里这把。
        if (weapons[i] == CSW_KNIFE) {
            clip = 0;
            reserve = 0;
        } else {
            if (entity > 0 && is_valid_ent(entity)) clip = cs_get_weapon_ammo(entity);
            reserve = cs_get_user_bpammo(id, weapons[i]);
        }
        get_user_ammo(id, weapons[i], cachedClip, cachedReserve);
        log_amx("BALDI_STATUS native_weapon=%s id=%d entity=%d clip=%d reserve=%d cached_clip=%d cached_reserve=%d",
            name, weapons[i], entity, clip, reserve, cachedClip, cachedReserve);
    }
}

public JoinTextMenu(message, destination, id)
{
    if (id == g_player && !g_scene && is_user_alive(id)) TrackSchoolBuy();
    if (id != g_player || is_user_alive(id)) return PLUGIN_CONTINUE;
    new text[64];
    get_msg_arg_string(4, text, charsmax(text));
    if (contain(text, "Team_Select") < 0 && contain(text, "CT_Select") < 0 &&
        contain(text, "Terrorist_Select") < 0) return PLUGIN_CONTINUE;
    remove_task(TASK_JOIN + id);
    set_task(0.2, "AutoJoin", TASK_JOIN + id);
    return PLUGIN_HANDLED;
}

public JoinVguiMenu(message, destination, id)
{
    if (id != g_player || is_user_alive(id)) return PLUGIN_CONTINUE;
    // 这三个菜单号来自 ReGameDLL 的 cdll_dll.h，分别是选队、选 T、选 CT。
    new menu = get_msg_arg_int(1);
    if (menu != 2 && menu != 26 && menu != 27) return PLUGIN_CONTINUE;
    remove_task(TASK_JOIN + id);
    set_task(0.2, "AutoJoin", TASK_JOIN + id);
    return PLUGIN_HANDLED;
}
