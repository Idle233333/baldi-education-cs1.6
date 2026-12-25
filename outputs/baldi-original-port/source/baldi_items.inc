// 道具按 Classic 1.4.3 的规矩来，按键和碰撞交给 CS。
// 位置和触发盒从原版 level2 导出，数值见 gameplay-scene.json。
#define ORIGINAL_PICKUPS 16
#define ORIGINAL_FACULTY 5
#define ORIGINAL_USE_OBJECTS 5
#define ITEM_EFFECTS 64

// 这组编号也用在 item%d.spr、道具栏和售货机里。新道具往后排，别把汽水排成钥匙。
enum {
    BAG_EMPTY, BAG_BAR, BAG_LOCK, BAG_KEYS, BAG_SODA, BAG_QUARTER,
    BAG_TAPE, BAG_CLOCK, BAG_WD, BAG_SCISSORS, BAG_BOOTS
};

new const g_pickupItem[ORIGINAL_PICKUPS] = {
    BAG_SCISSORS, BAG_BAR, BAG_LOCK, BAG_SODA, BAG_WD, BAG_SCISSORS, BAG_KEYS, BAG_SCISSORS,
    BAG_BOOTS, BAG_CLOCK, BAG_QUARTER, BAG_QUARTER, BAG_WD, BAG_QUARTER, BAG_BAR, BAG_TAPE
};
new const bool:g_pickupInitiallyActive[ORIGINAL_PICKUPS] = {
    true, true, true, true, true, true, true, true,
    true, true, true, true, true, false, true, true
};
// 这两个数是场景里的拾取点下标，别和上面的道具编号串了。
#define REWARD_QUARTER 13
#define RANDOM_QUARTER 10
new const Float:g_pickupOriginalRoot[16][3] = {
    { -332.800000, 524.800000, 51.200000 },
    { -819.200000, 1164.800000, 51.200000 },
    { 896.000000, -921.600000, 51.200000 },
    { -435.200000, 1510.400000, 51.200000 },
    { 1062.400000, -1702.400000, 51.200000 },
    { 652.800000, 166.400000, 51.200000 },
    { 1049.600000, 1011.200000, 51.200000 },
    { 371.200000, -819.200000, 51.200000 },
    { -1702.400000, 1356.800000, 51.200000 },
    { -523.520000, 115.200000, 51.200000 },
    { -537.600000, 217.600000, 51.200000 },
    { -960.000000, -192.000000, 51.200000 },
    { 1049.600000, 806.400000, 51.200000 },
    { 12.800000, -1958.400000, 51.200000 },
    { -1100.800000, -1510.400000, 51.200000 },
    { -191.104000, -979.200000, 51.200000 }
};
new const Float:g_pickupOriginalArt[16][3] = {
    { -332.800000, 524.800000, 64.000000 },
    { -819.200000, 1164.800000, 64.000000 },
    { 896.000000, -921.600000, 64.000000 },
    { -435.200000, 1510.400000, 64.000000 },
    { 1062.400000, -1702.400000, 64.000000 },
    { 652.800000, 166.400000, 64.000000 },
    { 1049.600000, 1011.200000, 64.000000 },
    { 371.200000, -819.200000, 64.000000 },
    { -1702.400000, 1356.800000, 64.000000 },
    { -536.320000, 115.200000, 64.000000 },
    { -537.600000, 217.600000, 64.000000 },
    { -960.000000, -192.000000, 64.000000 },
    { 1049.600000, 806.400000, 64.000000 },
    { 12.800000, -1958.400000, 64.000000 },
    { -1100.800000, -1510.400000, 64.000000 },
    { -191.104000, -979.200000, 64.000000 }
};
new const Float:g_pickupOriginalMin[16][3] = {
    { -352.000000, 505.600000, 51.200000 },
    { -838.400000, 1145.600000, 51.200000 },
    { 876.800000, -940.800000, 51.200000 },
    { -454.400000, 1491.200000, 51.200000 },
    { 1043.200000, -1721.600000, 51.200000 },
    { 633.600000, 147.200000, 51.200000 },
    { 1030.400000, 992.000000, 51.200000 },
    { 352.000000, -838.400000, 51.200000 },
    { -1721.600000, 1337.600000, 51.200000 },
    { -542.720000, 96.000000, 51.200000 },
    { -556.800000, 198.400000, 51.200000 },
    { -979.200000, -211.200000, 51.200000 },
    { 1030.400000, 787.200000, 51.200000 },
    { -6.400000, -1977.600000, 51.200000 },
    { -1120.000000, -1529.600000, 51.200000 },
    { -210.304000, -998.400000, 51.200000 }
};
new const Float:g_pickupOriginalMax[16][3] = {
    { -313.600000, 544.000000, 76.800000 },
    { -800.000000, 1184.000000, 76.800000 },
    { 915.200000, -902.400000, 76.800000 },
    { -416.000000, 1529.600000, 76.800000 },
    { 1081.600000, -1683.200000, 76.800000 },
    { 672.000000, 185.600000, 76.800000 },
    { 1068.800000, 1030.400000, 76.800000 },
    { 390.400000, -800.000000, 76.800000 },
    { -1683.200000, 1376.000000, 76.800000 },
    { -504.320000, 134.400000, 76.800000 },
    { -518.400000, 236.800000, 76.800000 },
    { -940.800000, -172.800000, 76.800000 },
    { 1068.800000, 825.600000, 76.800000 },
    { 32.000000, -1939.200000, 76.800000 },
    { -1081.600000, -1491.200000, 76.800000 },
    { -171.904000, -960.000000, 76.800000 }
};
new const Float:g_facultyMin[5][3] = {
    { 460.800000, 588.800000, 0.000000 },
    { 844.800000, -1331.200000, 0.000000 },
    { -691.200000, -1331.200000, 0.000000 },
    { -1331.200000, -307.200000, 0.000000 },
    { -1331.200000, -1971.200000, 0.000000 }
};
new const Float:g_facultyMax[5][3] = {
    { 1331.200000, 1203.200000, 128.000000 },
    { 1331.200000, -588.800000, 128.000000 },
    { -76.800000, -460.800000, 128.000000 },
    { -460.800000, 307.200000, 128.000000 },
    { -716.800000, -1100.800000, 128.000000 }
};
// 售货机填它卖的东西，电话和录音机填它接受的东西。
new const g_useObjectType[ORIGINAL_USE_OBJECTS] = {
    BAG_QUARTER, BAG_TAPE, BAG_SODA, BAG_BAR, BAG_SODA
};
new const Float:g_useObjectRoot[5][3] = {
    { -1408.000000, 2432.000000, 64.000000 },
    { 76.800000, 213.158000, 42.624000 },
    { -934.400000, -435.200000, 51.200000 },
    { 704.000000, 588.800000, 51.200000 },
    { -204.800000, 2227.200000, 51.200000 }
};
new const Float:g_useObjectMin[5][3] = {
    { -1427.200000, 2412.800000, 64.000000 },
    { 57.600000, 193.958000, 42.624000 },
    { -960.000000, -448.000000, 0.000000 },
    { 678.400000, 576.000000, 0.000000 },
    { -230.400000, 2214.400000, 0.000000 }
};
new const Float:g_useObjectMax[5][3] = {
    { -1388.800000, 2451.200000, 89.600000 },
    { 96.000000, 232.358000, 68.224000 },
    { -908.800000, -422.400000, 102.400000 },
    { 729.600000, 601.600000, 102.400000 },
    { -179.200000, 2240.000000, 102.400000 }
};

// BSODA 的速度和范围都取自 gameplay-scene.json 里的原版预制体，IsTrigger 允许汽水穿墙。
new const Float:g_sodaSpeed = 256.0, Float:g_sodaSpriteScale = 1.28;
new const Float:g_sodaMin[3] = { -64.0, -64.0, -64.0 };
new const Float:g_sodaMax[3] = { 64.0, 64.0, 64.0 };
new const Float:g_alarmSpriteScale = 1.28, Float:g_alarmArtOffset = 0.0;
new const Float:g_clockTickSeconds = 4.017143;
new const Float:g_tapeClosedOrigin[5][3] = {
    { -1408.000000, 2432.000000, 64.000000 },
    { 76.800000, 213.158000, 55.424000 },
    { 0.000000, 0.000000, 0.000000 },
    { 0.000000, 0.000000, 0.000000 },
    { 0.000000, 0.000000, 0.000000 }
};
new const Float:g_tapeClosedScale[ORIGINAL_USE_OBJECTS] = { 0.512000, 0.256000, 0.0, 0.0, 0.0 };

new g_items[3], g_itemSelected, g_pickupEntity[ORIGINAL_PICKUPS];
new bool:g_pickupAvailable[ORIGINAL_PICKUPS];
new Float:g_pickupRoot[ORIGINAL_PICKUPS][3],
    Float:g_pickupMin[ORIGINAL_PICKUPS][3], Float:g_pickupMax[ORIGINAL_PICKUPS][3];
new g_itemEffect[ITEM_EFFECTS], g_itemEffectType[ITEM_EFFECTS];
new Float:g_itemEffectStarted[ITEM_EFFECTS], Float:g_itemEffectVelocity[ITEM_EFFECTS][3];
new bool:g_alarmRang[ITEM_EFFECTS], Float:g_alarmNextTick[ITEM_EFFECTS];
new Float:g_bootsStarted, Float:g_bootsUntil;
new Float:g_sodaPushUntil[NPC_COUNT + 1];
new g_useObjectArt[ORIGINAL_USE_OBJECTS];
new const g_itemAudio[][] = { "soda_spray", "can_spray", "antihearing", "clocktick", "bell" };
enum { IA_SODA, IA_SPRAY, IA_TAPE, IA_CLOCK, IA_BELL };
new const g_itemNames[][] = {
    "Nothing", "Energy flavored Zesty Bar", "Yellow Door Lock", "Principal's Keys",
    "BSODA", "Quarter", "Baldi Anti Hearing and Disorienting Tape", "Alarm Clock",
    "WD-NoSquee (Door Type)", "Safety Scissors", "Big Ol' Boots"
};

PrecacheItems()
{
    new model[128], audio[128];
    for (new i = 1; i <= 10; i++) {
        formatex(model, charsmax(model), "sprites/baldi_original/items/item%d.spr", i);
        if (!file_exists(model)) {
            log_amx("Missing original item: %s", model);
            set_fail_state("Missing original item sprite");
            return;
        }
        precache_model(model);
    }
    precache_model("sprites/baldi_original/items/bsoda_spray.spr");
    precache_model("sprites/baldi_original/items/alarm_drop.spr");
    precache_model("sprites/baldi_original/items/tape_closed.spr");
    precache_model("sprites/baldi_original/items/tape_open.spr");
    precache_model("sprites/baldi_original/items/phone.spr");
    for (new i = 0; i < sizeof g_itemAudio; i++) {
        formatex(audio, charsmax(audio), "baldi_original/npc/%s.wav", g_itemAudio[i]);
        precache_sound(audio);
    }
}

InitItems()
{
    register_clcmd("baldi_item1", "CmdItemSelect");
    register_clcmd("baldi_item2", "CmdItemSelect");
    register_clcmd("baldi_item3", "CmdItemSelect");
    register_clcmd("baldi_item_next", "CmdItemNext");
    register_clcmd("baldi_item_prev", "CmdItemPrevious");
    register_clcmd("baldi_useitem", "CmdUseOriginalItem");
}

SpawnItems()
{
    ClearItems();
    for (new i = 0; i < ORIGINAL_PICKUPS; i++) {
        new Float:art[3];
        CopyVec(g_pickupOriginalRoot[i], g_pickupRoot[i]);
        CopyVec(g_pickupOriginalArt[i], art);
        CopyVec(g_pickupOriginalMin[i], g_pickupMin[i]);
        CopyVec(g_pickupOriginalMax[i], g_pickupMax[i]);
        if (i == RANDOM_QUARTER) {
            // QuarterExclusive 先取 1 到 15 之间的浮点数再四舍五入，换成随机整数，两头的概率就变了。
            // 原来的高度已经是离地 4 米，只用平移 X、Y。
            new target = floatround(random_float(1.0, 15.0));
            for (new axis = 0; axis < 2; axis++) {
                new Float:delta = g_hallTargets[target][axis] - g_pickupRoot[i][axis];
                g_pickupRoot[i][axis] += delta;
                art[axis] += delta;
                g_pickupMin[i][axis] += delta;
                g_pickupMax[i][axis] += delta;
            }
        }
        new model[128];
        formatex(model, charsmax(model), "sprites/baldi_original/items/item%d.spr", g_pickupItem[i]);
        g_pickupEntity[i] = CreateItemArt(model, art, 0.256);
        g_pickupAvailable[i] = g_pickupInitiallyActive[i];
        if (is_valid_ent(g_pickupEntity[i]))
            entity_set_int(g_pickupEntity[i], EV_INT_effects, g_pickupAvailable[i] ? 0 : EF_NODRAW);
    }
    for (new object = 0; object < ORIGINAL_USE_OBJECTS; object++) {
        if (g_useObjectType[object] == BAG_QUARTER || g_useObjectType[object] == BAG_TAPE) {
            g_useObjectArt[object] = CreateItemArt(
                g_useObjectType[object] == BAG_QUARTER
                    ? "sprites/baldi_original/items/phone.spr"
                    : "sprites/baldi_original/items/tape_open.spr",
                g_tapeClosedOrigin[object], g_tapeClosedScale[object]);
        }
    }
}

ClearItems()
{
    for (new i = 0; i < ORIGINAL_PICKUPS; i++) {
        if (g_pickupEntity[i] > 0 && is_valid_ent(g_pickupEntity[i])) remove_entity(g_pickupEntity[i]);
        g_pickupEntity[i] = 0;
        g_pickupAvailable[i] = false;
    }
    for (new i = 0; i < ITEM_EFFECTS; i++) RemoveItemEffect(i);
    for (new i = 0; i < ORIGINAL_USE_OBJECTS; i++) {
        if (g_useObjectArt[i] > 0 && is_valid_ent(g_useObjectArt[i])) remove_entity(g_useObjectArt[i]);
        g_useObjectArt[i] = 0;
    }
    for (new i = 0; i < NPC_COUNT + 1; i++) g_sodaPushUntil[i] = 0.0;
    for (new i = 0; i < 3; i++) g_items[i] = 0;
    g_itemSelected = 0;
    g_bootsUntil = 0.0;
    g_bootsStarted = 0.0;
}

CreateItemArt(const model[], const Float:origin[3], Float:scale)
{
    new ent = create_entity("info_target");
    if (!ent) return 0;
    entity_set_string(ent, EV_SZ_classname, "baldi_original_item");
    entity_set_model(ent, model);
    entity_set_origin(ent, origin);
    entity_set_int(ent, EV_INT_movetype, MOVETYPE_NONE);
    entity_set_int(ent, EV_INT_solid, SOLID_NOT);
    entity_set_int(ent, EV_INT_rendermode, kRenderTransAlpha);
    entity_set_float(ent, EV_FL_renderamt, 255.0);
    entity_set_float(ent, EV_FL_scale, scale);
    return ent;
}

AwardOriginalQuarter()
{
    if (is_valid_ent(g_pickupEntity[REWARD_QUARTER])) {
        g_pickupAvailable[REWARD_QUARTER] = true;
        entity_set_int(g_pickupEntity[REWARD_QUARTER], EV_INT_effects, 0);
    }
}

CollectOriginalItem(item)
{
    if (item < 1 || item >= sizeof g_itemNames) return;
    // 三格包先填第一个空位，满了才顶掉当前选中的。
    new slot = g_itemSelected;
    for (new i = 0; i < 3; i++) {
        if (!g_items[i]) {
            slot = i;
            break;
        }
    }
    g_items[slot] = item;
}

LoseOriginalItem(slot)
{
    if (slot >= 0 && slot < 3) g_items[slot] = 0;
}

public CmdItemSelect(id)
{
    if (!BaldiCanAct(id)) return PLUGIN_HANDLED;
    new command[24];
    read_argv(0, command, charsmax(command));
    g_itemSelected = clamp(command[10] - '1', 0, 2);
    return PLUGIN_HANDLED;
}

public CmdItemNext(id)
{
    if (BaldiCanAct(id)) g_itemSelected = (g_itemSelected + 1) % 3;
    return PLUGIN_HANDLED;
}

public CmdItemPrevious(id)
{
    if (BaldiCanAct(id)) g_itemSelected = (g_itemSelected + 2) % 3;
    return PLUGIN_HANDLED;
}

ItemAudio(sound, ent = 0)
{
    new audio[128];
    formatex(audio, charsmax(audio), "baldi_original/npc/%s.wav", g_itemAudio[sound]);
    if (ent > 0 && is_valid_ent(ent)) emit_sound(ent, CHAN_ITEM, audio, VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    else if (g_player && is_user_connected(g_player)) client_cmd(g_player, "spk ^"%s^"", audio);
}

bool:OriginalBootsActive() { return BaldiNow() < g_bootsUntil; }

// 拾取和使用道具都按 Unity 原来的触发盒瞄准，先拿 BSP 算出最近的遮挡。
// 墙后的售货机就别想了，学校没开通隔墙支付。
ItemAim(id, Float:eye[3], Float:direction[3], &Float:worldLimit)
{
    new Float:view[3], Float:angles[3], Float:end[3];
    pev(id, pev_origin, eye);
    pev(id, pev_view_ofs, view);
    for (new axis = 0; axis < 3; axis++) eye[axis] += view[axis];
    pev(id, pev_v_angle, angles);
    angle_vector(angles, ANGLEVECTOR_FORWARD, direction);
    for (new axis = 0; axis < 3; axis++) end[axis] = eye[axis] + direction[axis] * 8192.0;
    new trace = create_tr2();
    engfunc(EngFunc_TraceLine, eye, end, IGNORE_MONSTERS, id, trace);
    get_tr2(trace, TR_vecEndPos, end);
    worldLimit = get_distance_f(eye, end) + 2.0;
    free_tr2(trace);
}

bool:ItemRayBounds(const Float:eye[3], const Float:direction[3], const Float:mins[3], const Float:maxs[3], &Float:hit)
{
    // 把视线在三个轴上的有效区间取交集。平行于一对面时，只看眼睛在不在这两面之间。
    new Float:near = 0.0, Float:far = 8192.0;
    for (new axis = 0; axis < 3; axis++) {
        if (floatabs(direction[axis]) < 0.00001) {
            if (eye[axis] < mins[axis] || eye[axis] > maxs[axis]) return false;
        } else {
            new Float:entry = (mins[axis] - eye[axis]) / direction[axis];
            new Float:exitDistance = (maxs[axis] - eye[axis]) / direction[axis];
            if (entry > exitDistance) {
                new Float:swap = entry;
                entry = exitDistance;
                exitDistance = swap;
            }
            near = floatmax(near, entry);
            far = floatmin(far, exitDistance);
            if (near > far) return false;
        }
    }
    hit = near;
    return far >= 0.0;
}

bool:TryPickupItem(id)
{
    if (!BaldiCanAct(id)) return false;
    new Float:eye[3], Float:direction[3], Float:nearestHit, Float:player[3];
    ItemAim(id, eye, direction, nearestHit);
    pev(id, pev_origin, player);
    new chosen = -1;
    for (new i = 0; i < ORIGINAL_PICKUPS; i++) {
        if (!g_pickupAvailable[i] || get_distance_f(player, g_pickupRoot[i]) >= 10.0 * ORIGINAL_SCALE) continue;
        new Float:distance;
        if (ItemRayBounds(eye, direction, g_pickupMin[i], g_pickupMax[i], distance) && distance <= nearestHit) {
            chosen = i;
            nearestHit = distance;
        }
    }
    if (chosen < 0) return false;
    CollectOriginalItem(g_pickupItem[chosen]);
    g_pickupAvailable[chosen] = false;
    entity_set_int(g_pickupEntity[chosen], EV_INT_effects, EF_NODRAW);
    return true;
}

FindOriginalUseObject(id)
{
    new Float:eye[3], Float:direction[3], Float:nearestHit, Float:player[3];
    ItemAim(id, eye, direction, nearestHit);
    pev(id, pev_origin, player);
    new chosen = -1;
    for (new i = 0; i < ORIGINAL_USE_OBJECTS; i++) {
        if (get_distance_f(player, g_useObjectRoot[i]) > 10.0 * ORIGINAL_SCALE) continue;
        new Float:distance;
        if (ItemRayBounds(eye, direction, g_useObjectMin[i], g_useObjectMax[i], distance) && distance <= nearestHit) {
            chosen = i;
            nearestHit = distance;
        }
    }
    return chosen;
}

bool:ItemAimsAtPrize(id)
{
    if (!g_npcsStarted || g_npcDown[NPC_PRIZE]) return false;
    new Float:eye[3], Float:direction[3], Float:nearestHit,
        Float:origin[3], Float:mins[3], Float:maxs[3], Float:distance;
    ItemAim(id, eye, direction, nearestHit);
    pev(g_npc[NPC_PRIZE], pev_origin, origin);
    // 剪刀要碰到 First Prize 的原版触发盒。level2 给的是相对坐标，先换到地图里。
    for (new axis = 0; axis < 3; axis++) {
        mins[axis] = origin[axis] + g_prizeColliderMin[axis];
        maxs[axis] = origin[axis] + g_prizeColliderMax[axis];
    }
    return ItemRayBounds(eye, direction, mins, maxs, distance) && distance <= nearestHit;
}

PlayOriginalTape(object)
{
    if (g_aggressive) BaldiAntiHear(30.0);
    ItemAudio(IA_TAPE);
    if (g_useObjectArt[object] <= 0 || !is_valid_ent(g_useObjectArt[object]))
        g_useObjectArt[object] = CreateItemArt("sprites/baldi_original/items/tape_closed.spr",
            g_tapeClosedOrigin[object], g_tapeClosedScale[object]);
    else entity_set_model(g_useObjectArt[object], "sprites/baldi_original/items/tape_closed.spr");
}

public CmdUseOriginalItem(id)
{
    if (!BaldiCanAct(id)) return PLUGIN_HANDLED;
    new item = g_items[g_itemSelected], bool:used;
    switch (item) {
        case BAG_BAR: {
            g_stamina = 200.0;
            used = true;
        }
        case BAG_LOCK: used = DoorsUseLockItem(id);
        case BAG_KEYS: used = DoorsUseKeyItem(id);
        case BAG_SODA: {
            used = SpawnSodaSpray(id);
            if (used) {
                ResetOriginalGuilt(GUILT_DRINK, 1.0);
                ItemAudio(IA_SODA);
            }
        }
        case BAG_QUARTER: {
            new object = FindOriginalUseObject(id);
            if (object >= 0) {
                if (g_useObjectType[object] == BAG_BAR || g_useObjectType[object] == BAG_SODA) {
                    // 先交钱再拿货，满包也有空位。这里得直接返回，不然下面会把刚买的东西也扣了。
                    LoseOriginalItem(g_itemSelected);
                    CollectOriginalItem(g_useObjectType[object]);
                    return PLUGIN_HANDLED;
                }
                if (g_useObjectType[object] == BAG_QUARTER) {
                    PlayOriginalTape(object);
                    used = true;
                }
            }
        }
        case BAG_TAPE: {
            new object = FindOriginalUseObject(id);
            if (object >= 0 && g_useObjectType[object] == BAG_TAPE) {
                PlayOriginalTape(object);
                used = true;
            }
        }
        case BAG_CLOCK: used = SpawnOriginalAlarm(id);
        case BAG_WD: {
            used = DoorsUseWDItem(id);
            if (used) ItemAudio(IA_SPRAY);
        }
        case BAG_SCISSORS: {
            if (g_rope) {
                DisappointPlaytime();
                used = true;
            } else if (ItemAimsAtPrize(id)) {
                PrizeGoCrazy();
                used = true;
            }
        }
        case BAG_BOOTS: {
            g_bootsStarted = BaldiNow();
            g_bootsUntil = g_bootsStarted + 15.0;
            used = true;
        }
    }
    if (used) LoseOriginalItem(g_itemSelected);
    return PLUGIN_HANDLED;
}

RemoveItemEffect(slot)
{
    if (g_itemEffect[slot] > 0 && is_valid_ent(g_itemEffect[slot])) remove_entity(g_itemEffect[slot]);
    g_itemEffect[slot] = 0;
    g_itemEffectType[slot] = 0;
    g_alarmRang[slot] = false;
}

FreeItemEffectSlot()
{
    for (new i = 0; i < ITEM_EFFECTS; i++) if (!g_itemEffect[i] || !is_valid_ent(g_itemEffect[i])) return i;
    return -1;
}

bool:ItemsBlocksActor(ent, Float:now)
{
    if (ent == g_teacher) return now < g_sodaPushUntil[0];
    for (new i = 0; i < NPC_COUNT; i++) if (ent == g_npc[i]) return now < g_sodaPushUntil[i + 1];
    return false;
}

ItemsTick(const Float:player[3], Float:now)
{
    if (g_aggressive) {
        for (new i = 0; i < ORIGINAL_FACULTY; i++)
            if (PointInOriginalBounds(player, g_facultyMin[i], g_facultyMax[i])) {
                ResetOriginalGuilt(GUILT_FACULTY, 1.0);
                break;
            }
    }
    for (new i = 0; i < ITEM_EFFECTS; i++) {
        if (!g_itemEffect[i] || !is_valid_ent(g_itemEffect[i])) continue;
        new Float:age = now - g_itemEffectStarted[i];
        if (g_itemEffectType[i] == BAG_SODA) {
            if (age >= 30.0) {
                RemoveItemEffect(i);
                continue;
            }
            SodaTick(i, now);
        } else {
            if (age >= 35.0) {
                RemoveItemEffect(i);
                continue;
            }
            // 第 30 秒响，留 5 秒播铃声。闹钟只喊一次巴迪。
            if (age >= 30.0 && !g_alarmRang[i]) {
                new Float:origin[3];
                pev(g_itemEffect[i], pev_origin, origin);
                if (g_aggressive) BaldiHear(origin, 8.0);
                ItemAudio(IA_BELL, g_itemEffect[i]);
                g_alarmRang[i] = true;
            } else if (!g_alarmRang[i] && now >= g_alarmNextTick[i]) {
                ItemAudio(IA_CLOCK, g_itemEffect[i]);
                g_alarmNextTick[i] = now + g_clockTickSeconds;
            }
        }
    }
}

bool:SpawnSodaSpray(id)
{
    new slot = FreeItemEffectSlot();
    if (slot < 0) return false;
    new Float:origin[3], Float:angles[3], Float:viewForward[3];
    pev(id, pev_origin, origin);
    origin[2] += 14.2; // Unity 的根节点在 4 米，减去 CS 身体中心的 37，刚好差 14.2。
    pev(id, pev_v_angle, angles);
    angle_vector(angles, ANGLEVECTOR_FORWARD, viewForward);
    g_itemEffect[slot] = CreateItemArt("sprites/baldi_original/items/bsoda_spray.spr", origin, g_sodaSpriteScale);
    if (!g_itemEffect[slot]) return false;
    g_itemEffectType[slot] = BAG_SODA;
    g_itemEffectStarted[slot] = BaldiNow();
    for (new axis = 0; axis < 3; axis++) g_itemEffectVelocity[slot][axis] = viewForward[axis] * g_sodaSpeed;
    return true;
}

bool:SpawnOriginalAlarm(id)
{
    new slot = FreeItemEffectSlot();
    if (slot < 0) return false;
    new Float:origin[3];
    pev(id, pev_origin, origin);
    origin[2] += 14.2 + g_alarmArtOffset;
    g_itemEffect[slot] = CreateItemArt("sprites/baldi_original/items/alarm_drop.spr", origin, g_alarmSpriteScale);
    if (!g_itemEffect[slot]) return false;
    g_itemEffectType[slot] = BAG_CLOCK;
    g_itemEffectStarted[slot] = BaldiNow();
    g_alarmRang[slot] = false;
    g_alarmNextTick[slot] = BaldiNow();
    return true;
}

SodaTick(slot, Float:now)
{
    new Float:origin[3], Float:next[3];
    pev(g_itemEffect[slot], pev_origin, origin);
    for (new axis = 0; axis < 3; axis++) next[axis] = origin[axis] + g_itemEffectVelocity[slot][axis] * TICK;
    // 原版汽水只有胶囊触发器，所以直接往前走。被推的人还得走 MoveActor，穿墙这待遇只给汽水。
    entity_set_origin(g_itemEffect[slot], next);
    if (!g_npcsStarted) return;
    for (new actor = -1; actor < NPC_COUNT; actor++) {
        if (actor < 0 ? g_teacherDown : g_npcDown[actor]) continue;
        if (actor == NPC_BULLY || (actor == NPC_CRAFTERS && g_craftersGone)) continue;
        new ent = actor < 0 ? g_teacher : g_npc[actor];
        if (!is_valid_ent(ent)) continue;
        new Float:pos[3], Float:actorMin[3], Float:actorMax[3];
        pev(ent, pev_origin, pos);
        for (new axis = 0; axis < 3; axis++) {
            actorMin[axis] = pos[axis] + g_actorTriggerMin[actor + 1][axis];
            actorMax[axis] = pos[axis] + g_actorTriggerMax[actor + 1][axis];
        }
        // 把这一帧扫过的整段都算上，别让贴脸那一口漏过去。
        new bool:overlap = true;
        for (new axis = 0; axis < 3; axis++) {
            new Float:low = floatmin(origin[axis], next[axis]) + g_sodaMin[axis];
            new Float:high = floatmax(origin[axis], next[axis]) + g_sodaMax[axis];
            if (high < actorMin[axis] || low > actorMax[axis]) {
                overlap = false;
                break;
            }
        }
        if (!overlap) continue;
        new Float:pushed[3];
        CopyVec(pos, pushed);
        pushed[0] += g_itemEffectVelocity[slot][0] * TICK;
        pushed[1] += g_itemEffectVelocity[slot][1] * TICK;
        pushed[2] = 37.0;
        MoveActor(ent, pos, pushed);
        g_sodaPushUntil[actor + 1] = now + TICK * 1.5;
        if (actor < 0) {
            pev(ent, pev_origin, pushed);
            UpdateArt(pushed, 4.0);
        } else UpdateNpcArt(actor);
    }
}

OriginalItemInSlot(slot) { return slot >= 0 && slot < 3 ? g_items[slot] : 0; }
