// F5 / F6 换练习枪，F7 补弹，其余照 CS 原价买。
// 枪钱和 Quarter 分开记账，揣着一万六也别想在售货机白嫖汽水。
#define SCHOOL_REWARD 500
#define SCHOOL_SMOKE_SLOTS 4
new Float:g_smokeCenter[SCHOOL_SMOKE_SLOTS][3], Float:g_smokeUntil[SCHOOL_SMOKE_SLOTS];
new Float:g_dazedUntil[NPC_COUNT+1];
new g_smokeNext;

GearIndex(weapon)
{
    for (new i = 1; i < sizeof g_gearId; i++)
        if (g_gearId[i] == weapon) return i;
    return 0;
}

AwardSchoolKO(id)
{
    // 只在站着变成倒地的那一下结账，按伤害消息发钱，霰弹枪就成提款机了。
    if (g_scene || !BaldiCanAct(id)) return;
    cs_set_user_money(id, cs_get_user_money(id) + SCHOOL_REWARD, 1);
}

// 看 ShowMenu 就知道买枪菜单开没开。选枪、定价和扣钱都交给 CS。
// 先记状态，等出了引擎的消息回调，再由 SchoolBuyTick 通知客户端。
new bool:g_buyOpen, bool:g_buyNotified, g_buyLabel[48];

bool:SchoolBuyAllowed(id)
{
    return !g_scene && BaldiCanAct(id) && !g_rope && !g_destination;
}

public SchoolBuyCommand(id)
{
    return SchoolBuyAllowed(id) ? PLUGIN_CONTINUE : PLUGIN_HANDLED;
}

TrackSchoolBuy()
{
    new title[48];
    get_msg_arg_string(4, title, charsmax(title));
    g_buyOpen = bool:(get_msg_arg_int(1) && title[0] == '#' && contain(title, "Buy") >= 0);
    if (g_buyOpen) copy(g_buyLabel, charsmax(g_buyLabel), title);
    else g_buyLabel[0] = 0;
    if (g_testRunning && g_buyOpen) log_amx("BALDI_BUY native=%s keys=%d", title, get_msg_arg_int(1));
}

public SchoolMenuSelect(id)
{
    if (id != g_player || !g_buyOpen) return PLUGIN_CONTINUE;
    if (!SchoolBuyAllowed(id)) {
        CloseSchoolBuy();
        return PLUGIN_HANDLED;
    }
    // 选中分类后，CS 会紧跟着再发一次 ShowMenu 打开子菜单。
    g_buyOpen = false;
    g_buyLabel[0] = 0;
    return PLUGIN_CONTINUE;
}

CloseSchoolBuy()
{
    if (g_buyOpen && g_player && is_user_connected(g_player)) {
        engclient_cmd(g_player, "menuselect", "10");
        message_begin(MSG_ONE, get_user_msgid("ShowMenu"), _, g_player);
        write_short(0);
        write_char(0);
        write_byte(0);
        write_string("");
        message_end();
    }
    g_buyOpen = false;
    g_buyLabel[0] = 0;
    if (g_buyNotified) SendBaldiUI("K|0");
    g_buyNotified = false;
}

SchoolBuyTick()
{
    if (g_buyOpen && !SchoolBuyAllowed(g_player)) {
        CloseSchoolBuy();
        return;
    }
    if (g_buyOpen == g_buyNotified) return;
    g_buyNotified = g_buyOpen;
    if (g_buyOpen) SendBaldiUI("K|1");
    else SendBaldiUI("K|0");
}

HeldSchoolGear(id, bool:pistol)
{
    new owned = pev(id, pev_weapons);
    for (new i = 1; i < sizeof g_gearId; i++) {
        new weaponBit = 1 << g_gearId[i];
        if ((owned & weaponBit) && ((CSW_ALL_PISTOLS & weaponBit) != 0) == pistol) return i;
    }
    return 0;
}

GiveSchoolUtility(id, weapon, const classname[])
{
    if (!user_has_weapon(id, weapon)) give_item(id, classname);
    if (user_has_weapon(id, weapon)) cs_set_user_bpammo(id, weapon, 1);
}

bool:SelectSchoolGear(id, slot)
{
    if (g_scene || !BaldiCanAct(id) || slot < 0 || slot >= sizeof g_guns || g_shotWeapon) return false;
    if (slot == 0) {
        GiveSchoolUtility(id, CSW_FLASHBANG, "weapon_flashbang");
        GiveSchoolUtility(id, CSW_SMOKEGRENADE, "weapon_smokegrenade");
        engclient_cmd(id, "weapon_flashbang");
        return user_has_weapon(id, CSW_FLASHBANG) && user_has_weapon(id, CSW_SMOKEGRENADE);
    }
    new bool:pistol = (CSW_ALL_PISTOLS & (1 << g_gearId[slot])) != 0;
    if (!pistol && cs_get_user_shield(id)) engclient_cmd(id, "drop");
    new oldSlot = HeldSchoolGear(id, pistol);
    if (oldSlot && oldSlot != slot) {
        // RemoveAllItems 要到稍后才真正删掉武器。刚重开那一帧可能有两把
        // 同名同主的枪，跳过已经挂了 FL_KILLME 的那把。
        new oldWeapon = -1;
        while ((oldWeapon = find_ent_by_owner(oldWeapon, g_guns[oldSlot], id)) > 0) {
            if (pev(oldWeapon, pev_flags) & FL_KILLME) continue;
            if (ExecuteHamB(Ham_RemovePlayerItem, id, oldWeapon)) break;
        }
        if (oldWeapon <= 0) return false;
        set_pev(id, pev_weapons, pev(id, pev_weapons) & ~(1 << g_gearId[oldSlot]));
        ExecuteHamB(Ham_Item_Kill, oldWeapon);
    }
    // 只换这个槽。另一把枪的弹匣、身上的装备和兜里的钱都得原样留着。
    if (!user_has_weapon(id, g_gearId[slot])) give_item(id, g_guns[slot]);
    // 给新枪失败，尽量把原来那把还回去。
    if (!user_has_weapon(id, g_gearId[slot])) {
        if (oldSlot && oldSlot != slot && !user_has_weapon(id, g_gearId[oldSlot])) give_item(id, g_guns[oldSlot]);
        if (oldSlot) engclient_cmd(id, g_guns[oldSlot]);
        return false;
    }
    if (pistol) g_secondary = g_gearId[slot];
    else g_primary = g_gearId[slot];
    cs_set_user_bpammo(id, g_gearId[slot], g_gearReserve[slot]);
    engclient_cmd(id, g_guns[slot]);
    SendBaldiHud();
    remove_task(TASK_DIAGNOSTIC + id);
    set_task(0.3, "GearDiagnostic", TASK_DIAGNOSTIC + id);
    return true;
}

ResetSchoolUtility()
{
    for (new i = 0; i < sizeof g_dazedUntil; i++) g_dazedUntil[i] = 0.0;
    for (new i = 0; i < SCHOOL_SMOKE_SLOTS; i++) g_smokeUntil[i] = 0.0;
    g_smokeNext = 0;
    // F8 重开不换图，顺手清掉上一局还在半空的闪光和烟雾弹。
    new ent, model[48];
    while ((ent = find_ent_by_class(ent, "grenade")) > 0) {
        pev(ent, pev_model, model, charsmax(model));
        if (equal(model, "models/w_flashbang.mdl") || equal(model, "models/w_smokegrenade.mdl"))
            set_pev(ent, pev_flags, pev(ent, pev_flags) | FL_KILLME);
    }
}

// 巴迪的 actor 是 -1，眩晕表给他留第 0 格。
bool:SchoolDazed(actor, Float:now)
{
    return now < g_dazedUntil[actor + 1];
}

SchoolFlash(const Float:origin[3])
{
    new Float:now = BaldiNow(), Float:actorPos[3];
    for (new actor = -1; actor < NPC_COUNT; actor++) {
        if (actor == -1) {
            if (!g_aggressive || g_teacherDown) continue;
        } else if (actor == NPC_BULLY || !g_npcsStarted || g_npcDown[actor] ||
            (pev(g_npcArt[actor], pev_effects) & EF_NODRAW)) continue;
        pev(actor == -1 ? g_teacher : g_npc[actor], pev_origin, actorPos);
        if (get_distance_f(origin, actorPos) > 320.0 || !ClearSight(origin, actorPos)) continue;
        g_dazedUntil[actor + 1] = now + 3.0;
        if (actor == NPC_PRINCIPAL) g_ruleSeen = 0.0;
        if (actor == NPC_PRIZE) g_prizeSpeed = 0.0;
    }
}

SchoolSmoke(const Float:origin[3])
{
    CopyVec(origin, g_smokeCenter[g_smokeNext]);
    g_smokeUntil[g_smokeNext] = BaldiNow() + 12.0;
    g_smokeNext = (g_smokeNext + 1) % SCHOOL_SMOKE_SLOTS;
}

// 只认起爆那声，撞墙和回声都不算。弹三次墙也只能闪一次。
public SchoolUtilitySound(ent, channel, const sample[], Float:volume, Float:attenuation, flags, pitch)
{
    if (g_scene || !g_player || g_state != STATE_PLAYING || ent <= MaxClients ||
        !is_valid_ent(ent) || channel != CHAN_WEAPON && channel != CHAN_VOICE || flags & SND_STOP) return FMRES_IGNORED;
    new bool:smoke = bool:equal(sample, "weapons/sg_explode.wav");
    if (!smoke && !equal(sample, "weapons/flashbang-1.wav") &&
        !equal(sample, "weapons/flashbang-2.wav")) return FMRES_IGNORED;
    new classname[24];
    pev(ent, pev_classname, classname, charsmax(classname));
    if (!equal(classname, "grenade") || (pev(ent, pev_flags) & FL_KILLME)) return FMRES_IGNORED;
    new Float:point[3];
    pev(ent, pev_origin, point);
    if (g_testRunning) log_amx("BALDI_GEAR effect=%s pos=%.1f,%.1f,%.1f", sample, point[0], point[1], point[2]);
    if (smoke) SchoolSmoke(point); else SchoolFlash(point);
    return FMRES_IGNORED;
}

// 烟雾只挡视线。听脚步、碰到人、捡本子和开门都照常，别把烟算成一堵墙。
bool:SchoolSeesPlayer(const Float:origin[3], const Float:player[3])
{
    new Float:now = BaldiNow();
    for (new i = 0; i < SCHOOL_SMOKE_SLOTS; i++) {
        if (g_smokeUntil[i] > now && SegmentDistance(origin, player, g_smokeCenter[i]) < 122.0)
            return false;
    }
    return ClearSight(origin, player);
}
