// 换完枪等几帧，再查上一把有没有卸掉、HUD 有没有跟上。
new g_testSlot;

TestSchoolGear()
{
    g_primary = CSW_AK47;
    g_secondary = CSW_USP;
    g_testSlot = 1;
    StartRun(g_player);
    ActivateSpoop();
    g_stunned = BaldiNow() + 30.0;
    set_task(0.6, "TestNextGear", 769);
}

public TestNextGear()
{
    if (!g_testRunning || !is_user_alive(g_player)) return;
    new slot = g_testSlot++, id = g_player;
    if (slot > 1) TestCheck(get_user_weapon(id) == g_gearId[slot - 1], "gear_active_after_switch");
    new Float:target[3] = { 0.0, -1000.0, 37.0 }, Float:from[3] = { 0.0, -1080.0, 37.0 };
    new Float:aim[3];
    CopyVec(target, aim);
    aim[2] = 58.0;
    if (g_teacherDown) ReviveTeacher(BaldiNow());
    entity_set_origin(g_teacher, target);
    TestAimAt(from, aim);
    set_pev(id, pev_punchangle, g_zero);
    g_teacherDamage = 0.0;
    g_stunned = BaldiNow() + 30.0;
    if (slot <= 9) {
        new bool:equipped = SelectSchoolGear(id, slot);
        new weaponEntity = find_ent_by_owner(-1, g_guns[slot], id), weaponCount;
        for (new i = 1; i < sizeof g_gearId; i++)
            if (user_has_weapon(id, g_gearId[i])) weaponCount++;
        TestCheck(equipped && weaponEntity > 0 && weaponCount == 2 &&
            cs_get_user_bpammo(id, g_gearId[slot]) == g_gearReserve[slot],
            "gear_keeps_one_primary_one_secondary_with_reserve");
        if (weaponEntity > 0) {
            new clipBefore = cs_get_weapon_ammo(weaponEntity);
            ExecuteHamB(Ham_Weapon_PrimaryAttack, weaponEntity);
            log_amx("BALDI_GEAR slot=%d count=%d spent=%d score=%.1f",
                slot, weaponCount, clipBefore - cs_get_weapon_ammo(weaponEntity), g_teacherDamage);
            TestCheck(clipBefore - cs_get_weapon_ammo(weaponEntity) == 1 &&
                !g_shotWeapon && pev(g_teacher, pev_solid) == SOLID_NOT &&
                floatabs(g_teacherDamage - ACTOR_KO_DAMAGE / float(g_gearHits[slot])) < 0.01,
                "gear_native_single_shot_and_hit_meter");
        }
        set_task(0.25, "TestNextGear", 769);
        return;
    }
    TestCheck(SelectSchoolGear(id, 0) && cs_get_user_bpammo(id, CSW_FLASHBANG) == 1 &&
        cs_get_user_bpammo(id, CSW_SMOKEGRENADE) == 1 && user_has_weapon(id, CSW_AUG) &&
        user_has_weapon(id, CSW_DEAGLE), "gear_native_utility_preserves_other_slots");
    new testEnt = create_entity("info_target");
    entity_set_string(testEnt, EV_SZ_classname, "grenade");
    entity_set_origin(testEnt, target);
    SchoolUtilitySound(testEnt, CHAN_VOICE, "weapons/flashbang-1.wav", 1.0, ATTN_NORM, 0, PITCH_NORM);
    TestCheck(SchoolDazed(-1, BaldiNow()) && !SchoolDazed(-1, BaldiNow() + 3.01),
        "gear_flash_dazes_for_three_seconds");
    SchoolUtilitySound(testEnt, CHAN_WEAPON, "weapons/sg_explode.wav", 1.0, ATTN_NORM, 0, PITCH_NORM);
    TestCheck(!SchoolSeesPlayer(target, from) && ClearSight(target, from) &&
        floatabs(g_smokeUntil[0] - BaldiNow() - 12.0) < 0.01,
        "gear_smoke_only_blocks_visual_detection");
    remove_entity(testEnt);
    ResetSchoolUtility();
    set_task(1.0, "TestThrowFlash", 769);
}

// 上面定点测范围，这里让 ReGameDLL 真往脚下丢一颗，看看效果能不能传到 NPC。
TestNativeThrow(const weapon[])
{
    new weaponEntity = find_ent_by_owner(-1, weapon, g_player);
    if (weaponEntity <= 0) return;
    new Float:aimDown[3] = { 89.0, 90.0, 0.0 };
    set_pev(g_player, pev_v_angle, aimDown);
    set_pev(g_player, pev_angles, aimDown);
    set_pev(g_player, pev_fixangle, 1);
    set_pev(g_player, pev_punchangle, g_zero);
    ExecuteHamB(Ham_Weapon_PrimaryAttack, weaponEntity);
}

public TestThrowFlash()
{
    TestCheck(get_user_weapon(g_player) == CSW_FLASHBANG, "gear_utility_equipped");
    TestNativeThrow("weapon_flashbang");
    set_task(3.2, "TestNativeFlash", 769);
}

public TestNativeFlash()
{
    TestCheck(SchoolDazed(-1, BaldiNow()), "gear_native_flash_reached_actor");
    engclient_cmd(g_player, "weapon_smokegrenade");
    set_task(1.0, "TestThrowSmoke", 769);
}

public TestThrowSmoke()
{
    TestNativeThrow("weapon_smokegrenade");
    set_task(3.6, "TestNativeSmoke", 769);
}

public TestNativeSmoke()
{
    new Float:target[3] = { 0.0, -1000.0, 37.0 }, Float:from[3] = { 0.0, -1080.0, 37.0 };
    TestCheck(g_smokeNext == 1 && !SchoolSeesPlayer(target, from), "gear_native_smoke_breaks_sight");
    g_primary = CSW_AK47;
    g_secondary = CSW_USP;
    StartRun(g_player);
    TestCheck(!SchoolDazed(-1, BaldiNow()) && SchoolSeesPlayer(target, from),
        "gear_restart_clears_utility");
    set_task(0.6, "TestNativePurchases", 769);
}

// 沿着玩家买枪的顺序发命令，走完插件的过滤，再查 ReGameDLL 自己发的 ShowMenu。
TestNativeCategory(const number[], const expected[])
{
    amxclient_cmd(g_player, "buy");
    SchoolBuyTick();
    new bool:mainMenuVisible = g_buyOpen && g_buyNotified && equal(g_buyLabel, "#Buy");
    amxclient_cmd(g_player, "menuselect", number);
    SchoolBuyTick();
    TestCheck(mainMenuVisible && g_buyOpen && g_buyNotified && equal(g_buyLabel, expected),
        "buy_real_showmenu_and_submenu");
}

public TestNativePurchases()
{
    new id = g_player, vgui[8];
    get_user_info(id, "_vgui_menus", vgui, charsmax(vgui));
    log_amx("BALDI_BUY zone=%d vgui=%s anywhere=%d time=%d cash=%d", cs_get_user_buyzone(id), vgui,
        get_cvar_num("mp_buy_anywhere"), get_cvar_num("mp_buytime"), cs_get_user_money(id));
    TestCheck(cs_get_user_buyzone(id) && equal(vgui, "0") && get_cvar_num("mp_buytime") == -1,
        "buy_classic_school_shop");
    // 先拿开局的 800 试买 M4，再买沙鹰。买不起那一单不能扣钱，也不能吞枪。
    cs_set_user_money(id, 800, 0);
    TestNativeCategory("4", "#CT_BuyRifle");
    amxclient_cmd(id, "menuselect", "3");
    SchoolBuyTick();
    TestCheck(!g_buyOpen && !g_buyNotified && cs_get_user_money(id) == 800 && user_has_weapon(id, CSW_AK47) &&
        !user_has_weapon(id, CSW_M4A1), "buy_insufficient_funds_no_charge");
    TestNativeCategory("1", "#CT_BuyPistol");
    amxclient_cmd(id, "menuselect", "4");
    SchoolBuyTick();
    TestCheck(cs_get_user_money(id) == 150 && user_has_weapon(id, CSW_DEAGLE) &&
        !user_has_weapon(id, CSW_USP), "buy_native_pistol_650");
    AwardSchoolKO(id);
    TestCheck(cs_get_user_money(id) == 650, "buy_reward_credits_same_account");
    TestNativeCategory("8", "#CT_BuyItem");
    amxclient_cmd(id, "menuselect", "3");
    SchoolBuyTick();
    TestCheck(cs_get_user_money(id) == 450 && user_has_weapon(id, CSW_FLASHBANG),
        "buy_native_flash_200");
    set_task(0.4, "TestNativePrimaries", 769);
}

public TestNativePrimaries()
{
    new id = g_player;
    cs_set_user_money(id, 10000, 0);
    TestNativeCategory("4", "#CT_BuyRifle");
    amxclient_cmd(id, "menuselect", "3");
    SchoolBuyTick();
    TestCheck(cs_get_user_money(id) == 6900 && user_has_weapon(id, CSW_M4A1),
        "buy_native_rifle_3100");
    TestNativeCategory("5", "#BuyMachineGun");
    amxclient_cmd(id, "menuselect", "1");
    SchoolBuyTick();
    TestCheck(cs_get_user_money(id) == 1150 && user_has_weapon(id, CSW_M249) &&
        !user_has_weapon(id, CSW_M4A1), "buy_native_machinegun_5750");
    CmdAmmo(id);
    TestCheck(cs_get_user_bpammo(id, CSW_M249) == 200 && cs_get_user_bpammo(id, CSW_DEAGLE) == 35 &&
        cs_get_user_money(id) == 1150, "buy_free_refill_uses_purchased_slots");
    CmdAWP(id);
    TestCheck(cs_get_user_money(id) == 1150 && user_has_weapon(id, CSW_AWP) && !user_has_weapon(id, CSW_M249)
        && user_has_weapon(id, CSW_DEAGLE) && user_has_weapon(id, CSW_FLASHBANG),
        "buy_free_preset_keeps_purchases");
    TestNativeCategory("2", "#BuyShotgun");
    amxclient_cmd(id, "menuselect", "10");
    SchoolBuyTick();
    TestCheck(!g_buyOpen && !g_buyNotified && cs_get_user_money(id) == 1150, "buy_slot10_cancel");
    CmdAK47(id);
    TestCheck(cs_get_user_money(id) == 1150 && user_has_weapon(id, CSW_AK47) && !user_has_weapon(id, CSW_AWP),
        "buy_free_ak_preset_after_awp");
    cs_set_user_money(id, 4750, 0);
    TestNativeCategory("4", "#CT_BuyRifle");
    amxclient_cmd(id, "menuselect", "6");
    SchoolBuyTick();
    TestCheck(cs_get_user_money(id) == 0 && user_has_weapon(id, CSW_AWP) && !user_has_weapon(id, CSW_AK47),
        "buy_native_awp_4750");
    TestNativeCategory("3", "#CT_BuySubMachineGun");
    CmdPauseBaldi(id);
    SchoolBuyTick();
    amxclient_cmd(id, "buy");
    TestCheck(!g_buyOpen && !g_buyNotified && g_paused, "buy_modal_cancels_and_blocks_reentry");
    CmdResumeBaldi(id);
    g_primary = CSW_AK47;
    g_secondary = CSW_USP;
    StartRun(id);
    TestRealExitHulls();
}
