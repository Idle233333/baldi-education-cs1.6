// 门的位置和各状态的材质由 convert-scene.py 从 level2 导出。
// 时间、操作权限和噪声走主插件的 BaldiNow、BaldiCanAct 和 DoorNoise。
// g_player、g_collected、g_state、g_detention 也跟主流程共用。
#if defined _baldi_original_doors_included
  #endinput
#endif
#define _baldi_original_doors_included
#include "baldi_door_scene.inc"
#include "baldi_flow_scene.inc"

// 门长什么样和能不能过人得分开算。黄门合着也能推，破门后连门板都不画。
enum { DOOR_FACE_CLOSED, DOOR_FACE_OPEN, DOOR_FACE_LOCKED, DOOR_FACE_BROKEN };

new g_doorBody[ORIGINAL_DOOR_COUNT], g_doorOpenArt[ORIGINAL_DOOR_COUNT];
new g_doorLockedArt[ORIGINAL_DOOR_COUNT], g_doorSpeaker[ORIGINAL_DOOR_COUNT];
new Float:g_doorOpenUntil[ORIGINAL_DOOR_COUNT], Float:g_doorLockUntil[ORIGINAL_DOOR_COUNT];
new g_doorSilent[ORIGINAL_DOOR_COUNT], g_doorShown[ORIGINAL_DOOR_COUNT];
new bool:g_doorReady, Float:g_doorHintAt;
new bool:g_doorBroken[ORIGINAL_DOOR_COUNT];
new bool:g_principalPassing, bool:g_doorShotActive, bool:g_doorStoppedShot;
new const g_doorSounds[][] = {
    "baldi_original/npc/door_open.wav", "baldi_original/npc/door_close.wav",
    "baldi_original/npc/swingdoor_open.wav"
};

PrecacheDoors()
{
    for (new i = 0; i < sizeof g_doorSounds; i++) precache_sound(g_doorSounds[i]);
}

InitDoors()
{
    RegisterHam(Ham_TraceAttack, "func_wall", "OriginalDoorTraceAttack");
    new name[80], count;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        formatex(name, charsmax(name), "original_door_%d", g_originalDoorIds[i]);
        g_doorBody[i] = find_ent_by_tname(0, name);
        add(name, charsmax(name), "_open");
        g_doorOpenArt[i] = find_ent_by_tname(0, name);
        formatex(name, charsmax(name), "original_door_%d_locked", g_originalDoorIds[i]);
        g_doorLockedArt[i] = find_ent_by_tname(0, name);
        if (!g_doorBody[i] || !g_doorOpenArt[i]) {
            log_amx("Original door state entities missing: %d", g_originalDoorIds[i]);
            continue;
        }
        count++;
        if (!is_valid_ent(g_doorSpeaker[i])) g_doorSpeaker[i] = create_entity("info_target");
        if (is_valid_ent(g_doorSpeaker[i])) {
            entity_set_string(g_doorSpeaker[i], EV_SZ_classname, "baldi_door_audio");
            entity_set_origin(g_doorSpeaker[i], g_originalDoorCenter[i]);
            entity_set_int(g_doorSpeaker[i], EV_INT_solid, SOLID_NOT);
            entity_set_int(g_doorSpeaker[i], EV_INT_movetype, MOVETYPE_NONE);
            entity_set_int(g_doorSpeaker[i], EV_INT_effects, EF_NODRAW);
        }
    }
    InitEntrancePanels();
    g_doorReady = true;
    ResetDoors();
    log_amx("Original door states initialized: %d/%d", count, ORIGINAL_DOOR_COUNT);
}

ResetDoors()
{
    g_doorShotActive = false;
    g_doorStoppedShot = false;
    g_principalPassing = false;
    g_doorHintAt = 0.0;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        g_doorBroken[i] = false;
        g_doorOpenUntil[i] = 0.0;
        g_doorLockUntil[i] = 0.0;
        g_doorSilent[i] = 0;
        g_doorShown[i] = -1;
        DoorApply(i);
    }
}

DoorIndex(ent)
{
    if (!ent) return -1;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++)
        if (ent == g_doorBody[i] || ent == g_doorOpenArt[i] || ent == g_doorLockedArt[i]) return i;
    return -1;
}

bool:DoorIsSwinging(ent)
{
    new i = DoorIndex(ent);
    return i >= 0 && g_originalDoorSwing[i];
}

bool:DoorIsLocked(ent)
{
    new i = DoorIndex(ent);
    if (i < 0 || g_doorBroken[i]) return false;
    return g_doorLockUntil[i] > BaldiNow() || (g_originalDoorSwing[i] && g_collected < 2);
}

DoorVisibility(ent, bool:visible)
{
    if (!is_valid_ent(ent)) return;
    new effects = pev(ent, pev_effects);
    set_pev(ent, pev_effects, visible ? effects & ~EF_NODRAW : effects | EF_NODRAW);
    set_pev(ent, pev_renderamt, visible ? 255.0 : 0.0);
}

// 原场景的门是一个平面，编进 BSP 后有点厚度。
// 斜着蹭门框时，中心点过了门槛，肩膀可能还在门里。这里得量整个碰撞盒。
bool:DoorwayOccupied(i)
{
    if (!g_player || !is_user_alive(g_player)) return false;
    new Float:pos[3], Float:lo[3], Float:hi[3];
    pev(g_player, pev_origin, pos);
    pev(g_player, pev_mins, lo);
    pev(g_player, pev_maxs, hi);
    for (new axis = 0; axis < 3; axis++) {
        if (pos[axis] + hi[axis] < g_originalDoorMins[i][axis] - 2.0 ||
            pos[axis] + lo[axis] > g_originalDoorMaxs[i][axis] + 2.0) return false;
    }
    return true;
}

DoorApply(i)
{
    if (!is_valid_ent(g_doorBody[i])) return;
    new Float:now = BaldiNow();
    new bool:locked = DoorIsLocked(g_doorBody[i]);
    new bool:opened = g_doorOpenUntil[i] > now && !(g_originalDoorSwing[i] && locked);
    new bool:solid = g_originalDoorSwing[i] ? locked : !opened;
    // 玩家还卡在门缝里，晚 0.1 秒再关。计时到点和校长穿门回来都得让一下。
    if (!g_doorBroken[i] && solid && g_doorShown[i] == DOOR_FACE_OPEN && DoorwayOccupied(i)) {
        opened = true;
        solid = false;
        g_doorOpenUntil[i] = now + 0.1;
    }
    // 前两本没拿齐，黄门只显示普通关门贴图。真用上门锁道具才换 SwingDoor0_Locked。
    new shown = opened ? DOOR_FACE_OPEN :
        (g_originalDoorSwing[i] && g_doorLockUntil[i] > now ? DOOR_FACE_LOCKED : DOOR_FACE_CLOSED);
    if (g_doorBroken[i]) {
        shown = DOOR_FACE_BROKEN;
        solid = false;
    }
    if (shown != g_doorShown[i]) {
        DoorVisibility(g_doorBody[i], shown == DOOR_FACE_CLOSED);
        DoorVisibility(g_doorOpenArt[i], shown == DOOR_FACE_OPEN);
        DoorVisibility(g_doorLockedArt[i], shown == DOOR_FACE_LOCKED);
        g_doorShown[i] = shown;
    }
    if (g_doorShotActive && g_originalDoorSwing[i] && shown == DOOR_FACE_CLOSED) solid = true;
    DoorCollision(i, solid && !g_principalPassing ? SOLID_BSP : SOLID_NOT);
    if (is_valid_ent(g_doorOpenArt[i])) set_pev(g_doorOpenArt[i], pev_solid, SOLID_NOT);
    if (is_valid_ent(g_doorLockedArt[i])) set_pev(g_doorLockedArt[i], pev_solid, SOLID_NOT);
}

DoorCollision(i, solidType)
{
    if (pev(g_doorBody[i], pev_solid) != solidType) {
        set_pev(g_doorBody[i], pev_solid, solidType);
        new Float:origin[3];
        pev(g_doorBody[i], pev_origin, origin);
        engfunc(EngFunc_SetOrigin, g_doorBody[i], origin); // 原地放一次，刷新引擎里的碰撞记录。
    }
}

// 校长追人有门禁特权。只在他寻路和移动检测时临时撤掉门的碰撞，墙照样挡。
// 门的开合画面和锁的倒计时都不动，轮到玩家前就把碰撞补回去。
PrincipalDoors(bool:ignore)
{
    if (!g_doorReady || g_principalPassing == ignore) return;
    g_principalPassing = ignore;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        if (g_doorBroken[i] || !is_valid_ent(g_doorBody[i])) continue;
        if (ignore) DoorCollision(i, SOLID_NOT);
        else DoorApply(i);
    }
}

// 黄门没锁时，合着也能推开。只在开枪期间给还没打烂的闭合门板补碰撞。
DoorShotBegin()
{
    g_doorStoppedShot = false;
    if (!g_doorReady || !BaldiCanAct(g_player)) return;
    g_doorShotActive = true;
    if (g_collected < 2) return;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++)
        if (g_originalDoorSwing[i] && !g_doorBroken[i]) DoorApply(i);
}

DoorShotEnd()
{
    g_doorStoppedShot = false;
    if (!g_doorShotActive) return;
    g_doorShotActive = false;
    if (g_collected < 2) return;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++)
        if (g_originalDoorSwing[i] && !g_doorBroken[i]) DoorApply(i);
}

public OriginalDoorTraceAttack(ent, attacker, Float:damage, Float:direction[3], trace, bits)
{
    if (!g_doorShotActive || !(bits & DMG_BULLET) || damage <= 0.0 ||
        !BaldiCanAct(attacker)) return HAM_IGNORED;
    new i = DoorIndex(ent);
    if (i < 0 || g_doorBody[i] != ent || g_doorBroken[i] || g_doorShown[i] == DOOR_FACE_OPEN) return HAM_IGNORED;
    // 两本之前，这一发到此为止。CS 的穿透检测还可能继续往门后找人。
    if (g_collected < 2) {
        g_doorStoppedShot = true;
        return HAM_SUPERCEDE;
    }
    g_doorBroken[i] = true;
    g_doorOpenUntil[i] = 0.0;
    g_doorLockUntil[i] = 0.0;
    g_doorSilent[i] = 0;
    DoorApply(i);
    DoorSound(i, g_originalDoorSwing[i] ? 2 : 0);
    DoorNoise(g_originalDoorCenter[i], 3.0);
    return HAM_SUPERCEDE;
}

DoorSound(i, sample)
{
    if (is_valid_ent(g_doorSpeaker[i]))
        emit_sound(g_doorSpeaker[i], CHAN_BODY, g_doorSounds[sample], 1.0, ATTN_NORM, 0, PITCH_NORM);
}

DoorOpen(i, activator)
{
    if (activator == g_player && !BaldiCanAct(activator)) return;
    if (i < 0 || g_doorBroken[i] || !is_valid_ent(g_doorBody[i]) || DoorIsLocked(g_doorBody[i])) return;
    new Float:now = BaldiNow(), bool:wasOpen = g_doorOpenUntil[i] > now;
    if (!wasOpen && (g_originalDoorSwing[i] || g_doorSilent[i] <= 0)) DoorSound(i, g_originalDoorSwing[i] ? 2 : 0);
    if (activator == g_player && (!g_originalDoorSwing[i] || !wasOpen)) {
        if (g_doorSilent[i] <= 0) DoorNoise(g_originalDoorCenter[i], 1.0);
        else if (!g_originalDoorSwing[i]) g_doorSilent[i]--;
    }
    g_doorOpenUntil[i] = now + (g_originalDoorSwing[i] ? 2.0 : 3.0);
    DoorApply(i);
}

DoorLock(ent, Float:seconds)
{
    new i = DoorIndex(ent);
    if (i < 0 || g_doorBroken[i]) return;
    g_doorLockUntil[i] = BaldiNow() + floatmax(0.0, seconds);
    if (g_originalDoorSwing[i]) g_doorOpenUntil[i] = 0.0;
    DoorApply(i);
}

DoorUnlock(ent)
{
    new i = DoorIndex(ent);
    if (i < 0) return;
    g_doorLockUntil[i] = 0.0;
    DoorApply(i);
}

DoorSilence(ent, opens = 4)
{
    new i = DoorIndex(ent);
    if (i >= 0 && !g_originalDoorSwing[i]) g_doorSilent[i] = opens;
}

DoorsLockOffice(Float:seconds) { DoorLock(find_ent_by_tname(0, "original_door_9169"), seconds); }
DoorsUnlockOffice() { DoorUnlock(find_ent_by_tname(0, "original_door_9169")); }

Float:DoorDistance(i, const Float:origin[3])
{
    new Float:nearest[3];
    for (new axis = 0; axis < 3; axis++)
        nearest[axis] = floatclamp(origin[axis], g_originalDoorMins[i][axis], g_originalDoorMaxs[i][axis]);
    return get_distance_f(origin, nearest);
}

DoorAimTarget(id, Float:distance = 192.0)
{
    if (!is_user_alive(id) || !BaldiCanAct(id)) return 0;
    new Float:start[3], Float:view[3], Float:angles[3], Float:aimDirection[3];
    pev(id, pev_origin, start);
    pev(id, pev_view_ofs, view);
    pev(id, pev_v_angle, angles);
    for (new k = 0; k < 3; k++) start[k] += view[k];
    engfunc(EngFunc_MakeVectors, angles);
    global_get(glb_v_forward, aimDirection);
    new bestDoor = -1;
    new Float:bestDistance = distance + 1.0;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        if (g_doorBroken[i] || !is_valid_ent(g_doorBody[i])) continue;
        // 沿三个轴依次缩小射线落在门板内的区间。只要有一个轴错开，这扇门就够不着。
        new Float:near = 0.0, Float:far = distance;
        new bool:intersects = true;
        for (new axis = 0; axis < 3; axis++) {
            new Float:lo = g_originalDoorMins[i][axis] - 1.0, Float:hi = g_originalDoorMaxs[i][axis] + 1.0;
            if (floatabs(aimDirection[axis]) < 0.00001) {
                if (start[axis] < lo || start[axis] > hi) {
                    intersects = false;
                    break;
                }
            } else {
                new Float:entry = (lo - start[axis]) / aimDirection[axis],
                    Float:exitDistance = (hi - start[axis]) / aimDirection[axis];
                if (entry > exitDistance) {
                    new Float:swap = entry;
                    entry = exitDistance;
                    exitDistance = swap;
                }
                near = floatmax(near, entry);
                far = floatmin(far, exitDistance);
                if (near > far) {
                    intersects = false;
                    break;
                }
            }
        }
        if (!intersects || near >= bestDistance) continue;
        new Float:end[3];
        for (new k = 0; k < 3; k++) end[k] = start[k] + aimDirection[k] * (near + 2.0);
        // 门框前要是还有堵墙，准星对得再准也不能隔墙开门。
        new trace = create_tr2();
        engfunc(EngFunc_TraceLine, start, end, IGNORE_MONSTERS, id, trace);
        new Float:fraction;
        get_tr2(trace, TR_flFraction, fraction);
        new blocker = get_tr2(trace, TR_pHit);
        free_tr2(trace);
        if (fraction < 0.97 && blocker != g_doorBody[i]) continue;
        bestDoor = i;
        bestDistance = near;
    }
    return bestDoor >= 0 ? g_doorBody[bestDoor] : 0;
}

OpenNearbyDoors(const Float:origin[3], activator = 0)
{
    if (!g_doorReady || g_principalPassing) return;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        // 普通门留给 NPC 自动触发。玩家得按 E 或点击。
        if (activator == g_player && !g_originalDoorSwing[i]) continue;
        if (DoorDistance(i, origin) <= 48.0) DoorOpen(i, activator);
    }
}

DoorsTick()
{
    if (!g_doorReady) return;
    new Float:now = BaldiNow();
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        if (g_doorOpenUntil[i] > 0.0 && g_doorOpenUntil[i] <= now) {
            if (!g_originalDoorSwing[i] && DoorwayOccupied(i)) {
                g_doorOpenUntil[i] = now + 0.1;
                continue;
            }
            g_doorOpenUntil[i] = 0.0;
            if (!g_originalDoorSwing[i] && g_doorSilent[i] <= 0) DoorSound(i, 1);
        }
        DoorApply(i);
    }
    if (!g_player || !is_user_alive(g_player) || !BaldiCanAct(g_player)) return;
    new Float:origin[3];
    pev(g_player, pev_origin, origin);
    OpenNearbyDoors(origin, g_player);
    if (now >= g_doorHintAt) {
        for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
            if (g_originalDoorSwing[i] && g_collected < 2 && DoorDistance(i, origin) < 64.0) {
                client_print(g_player, print_center, "Collect the first 2 notebooks to unlock yellow doors. (%d/2)", g_collected);
                g_doorHintAt = now + 3.0;
                break;
            }
        }
    }
}

bool:DoorsUseLockItem(id)
{
    new ent = DoorAimTarget(id, 128.0);
    if (!ent || !DoorIsSwinging(ent)) return false;
    if (DoorwayOccupied(DoorIndex(ent))) return false;
    DoorLock(ent, 15.0);
    return true;
}

bool:DoorsUseKeyItem(id)
{
    new ent = DoorAimTarget(id, 128.0);
    if (!ent || DoorIsSwinging(ent) || !DoorIsLocked(ent)) return false;
    DoorUnlock(ent);
    DoorOpen(DoorIndex(ent), 0); // 钥匙按原版 OpenDoor 走，不喊巴迪，也不扣静音次数。
    // 门开了，留堂还没结束。溜出去照样算违规。
    return true;
}

bool:DoorsUseWDItem(id)
{
    new ent = DoorAimTarget(id, 128.0);
    if (!ent || DoorIsSwinging(ent)) return false;
    DoorSilence(ent, 4);
    return true;
}

// 原版 EntranceScript 把整个门厅升降一格。这里左右两片 WhiteBrickWall 烘进了天花板上方，挪不动。
// 门厅落下时，拿中间那块墙复制两份补左右，地图还留在正中间。
new g_entrancePanel[EXITS][3], g_entranceDecor[EXITS][3], g_entranceMap[EXITS];
new g_entranceAxis[EXITS], Float:g_entranceCenter[EXITS][3];

InitEntrancePanels()
{
    for (new i = 0; i < EXITS; i++) {
        new name[64], model[32];
        formatex(name, charsmax(name), "original_entrance_%d", g_flowEntranceIds[i]);
        new body = find_ent_by_tname(0, name);
        add(name, charsmax(name), "_map");
        g_entranceMap[i] = find_ent_by_tname(0, name);
        if (!body || !g_entranceMap[i]) {
            set_fail_state("Original entrance brush missing");
            return;
        }
        g_entrancePanel[i][1] = body;
        get_brush_entity_origin(body, g_entranceCenter[i]);
        pev(body, pev_model, model, charsmax(model));
        new Float:size[3];
        pev(body, pev_size, size);
        new axis = size[0] < size[1] ? 0 : 1;
        g_entranceAxis[i] = axis;
        for (new side = 0; side <= 2; side += 2) {
            new ent = create_entity("func_wall");
            if (!ent) {
                set_fail_state("Could not create entrance side panels");
                return;
            }
            entity_set_model(ent, model);
            DispatchSpawn(ent);
            g_entrancePanel[i][side] = ent;
        }
        // 按 level2 坐标找门厅的牌子和盆栽，BSP 重编后模型编号可能会变。
        // 教职工办公室也有块牌子，走廊里也有盆栽，别一块儿搬了。
        new Float:outward = (g_flowExitMins[i][axis] > g_entranceCenter[i][axis]) ? 1.0 : -1.0;
        new Float:pos[3], Float:target[3], decor;
        CopyVec(g_entranceCenter[i], target);
        target[axis] -= outward * 64.0;
        target[2] = 111.36;
        while ((decor = find_ent_by_class(decor, "func_illusionary")) > 0) {
            get_brush_entity_origin(decor, pos);
            if (get_distance_f(pos, target) < 2.0) {
                g_entranceDecor[i][1] = decor;
                break;
            }
        }
        new sprite[96];
        decor = 0;
        target[axis] += outward * 153.6;
        target[2] = 64.0;
        while ((decor = find_ent_by_class(decor, "env_sprite")) > 0) {
            pev(decor, pev_model, sprite, charsmax(sprite));
            if (!equal(sprite, "sprites/baldi_original/static_plant.spr")) continue;
            pev(decor, pev_origin, pos);
            new side = pos[1 - axis] < g_entranceCenter[i][1 - axis] ? 0 : 2;
            target[1 - axis] = g_entranceCenter[i][1 - axis] + (side == 0 ? -140.8 : 140.8);
            if (get_distance_f(pos, target) < 2.0) g_entranceDecor[i][side] = decor;
        }
        log_amx("BALDI_ENTRANCE id=%d axis=%d sign=%d plants=%d,%d", g_flowEntranceIds[i], axis,
            g_entranceDecor[i][1], g_entranceDecor[i][0], g_entranceDecor[i][2]);
        DoorsSetEntrance(g_flowEntranceIds[i], true);
    }
}

DoorsSetEntrance(entranceId, bool:raised, bool:finale = false)
{
    new i;
    while (i < EXITS && g_flowEntranceIds[i] != entranceId) i++;
    if (i == EXITS) return;
    new Float:offset[3];
    if (!raised) CopyVec(g_flowEntranceLowerOffset, offset);
    new bool:mapVisible = finale && !raised;
    for (new k = 0; k < 3; k++) {
        new ent = g_entrancePanel[i][k];
        if (!ent) continue;
        offset[1 - g_entranceAxis[i]] = float(k - 1) * 128.0;
        set_pev(ent, pev_solid, raised ? SOLID_NOT : SOLID_BSP);
        engfunc(EngFunc_SetOrigin, ent, offset);
        DoorVisibility(ent, !raised && !(k == 1 && mapVisible));
        if (g_entranceDecor[i][k]) DoorVisibility(g_entranceDecor[i][k], raised);
    }
    new art = g_entranceMap[i];
    if (art) {
        offset[1 - g_entranceAxis[i]] = 0.0;
        set_pev(art, pev_solid, SOLID_NOT);
        engfunc(EngFunc_SetOrigin, art, offset);
        DoorVisibility(art, mapVisible);
    }
}

// 有些人点一下鼠标连 50 毫秒都用不了。逐条收按键，等下一帧逻辑更新就漏了。
bool:DoorsPlayerInput(id, buttons, oldbuttons)
{
    if (!BaldiCanAct(id) || !((buttons & ~oldbuttons) & (IN_USE | IN_ATTACK))) return false;
    if (g_collected >= 2 && !(buttons & IN_USE) && get_user_weapon(id) != CSW_KNIFE) return false;
    new ent = DoorAimTarget(id), i = DoorIndex(ent);
    if (i < 0) return false;
    if (!DoorIsLocked(ent)) DoorOpen(i, id);
    return true;
}

// 只在 --selftest 里跑。普通门和默认不挡路的黄门都得在实图上试。
TestDoorGunplay()
{
    StartRun(g_player);
    new ordinary = -1, yellow = -1;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        if (g_originalDoorSwing[i]) yellow = i;
        else ordinary = i;
    }
    if (ordinary < 0 || yellow < 0) {
        TestCheck(false, "door_gunplay_fixtures");
        return;
    }
    new trace = create_tr2(), Float:src[3], Float:dst[3], Float:dir[3], hits;
    for (new i = 0; i < ORIGINAL_DOOR_COUNT; i++) {
        g_collected = 1;
        DoorApply(i);
        new axis = g_originalDoorMaxs[i][0] == g_originalDoorMins[i][0] ? 0 : 1;
        CopyVec(g_originalDoorCenter[i], src);
        CopyVec(src, dst);
        CopyVec(g_zero, dir);
        src[axis] -= 24.0;
        dst[axis] += 24.0;
        dir[axis] = 1.0;
        if (i == ordinary || i == yellow) {
            DoorShotBegin();
            engfunc(EngFunc_TraceLine, src, dst, DONT_IGNORE_MONSTERS, g_player, trace);
            new firstHit = get_tr2(trace, TR_pHit);
            if (firstHit == g_doorBody[i])
                ExecuteHamB(Ham_TraceAttack, firstHit, g_player, 25.0, dir, trace, DMG_BULLET);
            new bool:stopped = g_doorStoppedShot;
            DoorShotEnd();
            TestCheck(stopped && !g_doorStoppedShot, "protected_door_stops_only_the_current_shot");
            TestCheck(firstHit == g_doorBody[i] && !g_doorBroken[i] && pev(g_doorBody[i], pev_solid) == SOLID_BSP,
                "first_notebook_blocks_door_breakage");
            src[2] = 37.0;
            dst[2] = 37.0;
            PrincipalDoors(true);
            engfunc(EngFunc_TraceHull, src, dst, IGNORE_MONSTERS, HULL_HUMAN, g_player, trace);
            new Float:fraction;
            get_tr2(trace, TR_flFraction, fraction);
            PrincipalDoors(false);
            engfunc(EngFunc_TraceHull, src, dst, IGNORE_MONSTERS, HULL_HUMAN, g_player, trace);
            TestCheck(fraction > 0.999 && get_tr2(trace, TR_pHit) == g_doorBody[i],
                "principal_path_ignores_door_then_restores_player_collision");
            src[2] = 64.0;
            dst[2] = 64.0;
        }
        g_collected = 2;
        DoorApply(i);
        if (i == yellow || i == ordinary) DoorLock(g_doorBody[i], 15.0);
        DoorShotBegin();
        engfunc(EngFunc_TraceLine, src, dst, DONT_IGNORE_MONSTERS, g_player, trace);
        new hit = get_tr2(trace, TR_pHit);
        if (hit == g_doorBody[i])
            ExecuteHamB(Ham_TraceAttack, hit, g_player, 25.0, dir, trace, DMG_BULLET);
        new bool:allowed = !g_doorStoppedShot;
        DoorShotEnd();
        DoorLock(g_doorBody[i], 15.0);
        DoorOpen(i, 0);
        DoorApply(i);
        engfunc(EngFunc_TraceLine, src, dst, IGNORE_MONSTERS, g_player, trace);
        new Float:clear;
        get_tr2(trace, TR_flFraction, clear);
        if (allowed && hit == g_doorBody[i] && g_doorBroken[i] && g_doorShown[i] == DOOR_FACE_BROKEN &&
            (pev(g_doorBody[i], pev_effects) & EF_NODRAW) && (pev(g_doorOpenArt[i], pev_effects) & EF_NODRAW) &&
            !DoorIsLocked(g_doorBody[i]) && clear > 0.999) hits++;
        else log_amx("BALDI_DOOR_TEST id=%d hit=%d expected=%d clear=%.3f state=%d",
            g_originalDoorIds[i], hit, g_doorBody[i], clear, g_doorShown[i]);
    }
    free_tr2(trace);
    TestCheck(hits == ORIGINAL_DOOR_COUNT, "two_books_allow_breaking_all_23_doors_including_locked_panels");
    DoorsTick();
    TestCheck(g_doorBroken[ordinary] && g_doorBroken[yellow] && !DoorsUseLockItem(g_player),
        "broken_doors_stay_open_and_cannot_consume_lock");
    StartRun(g_player);
    TestCheck(!g_doorStoppedShot && !g_doorBroken[ordinary] && !g_doorBroken[yellow] &&
        pev(g_doorBody[ordinary], pev_solid) == SOLID_BSP && DoorIsLocked(g_doorBody[yellow]),
        "new_run_restores_door_panels_and_initial_locks");
}

// 中间和左右都要试，人能过、视线能通才算开门。测完恢复四个入口，免得下一项吃闭门羹。
TestEntrancePanels()
{
    StartRun(g_player);
    new tr = create_tr2();
    for (new phase = 0; phase < 4; phase++) {
        new bool:raised = phase == 0 || phase == 2;
        new bool:finale = phase == 3;
        new clear, blocked, visible;
        for (new i = 0; i < EXITS; i++) {
            DoorsSetEntrance(g_flowEntranceIds[i], raised, finale);
            new axis = g_entranceAxis[i];
            for (new k = 0; k < 3; k++) {
                new Float:start[3], Float:end[3], Float:fraction;
                CopyVec(g_entranceCenter[i], start);
                start[1 - axis] += float(k - 1) * 128.0;
                start[2] = 37.0;
                start[axis] -= 24.0;
                CopyVec(start, end);
                end[axis] += 48.0;
                new body = g_entrancePanel[i][k], decor = g_entranceDecor[i][k];
                engfunc(EngFunc_TraceHull, start, end, IGNORE_MONSTERS, HULL_HUMAN, g_player, tr);
                get_tr2(tr, TR_flFraction, fraction);
                new bool:walk = fraction >= 0.999 && !get_tr2(tr, TR_StartSolid);
                new bool:hit = get_tr2(tr, TR_pHit) == body;
                start[2] = 64.0;
                end[2] = 64.0;
                engfunc(EngFunc_TraceLine, start, end, IGNORE_MONSTERS, g_player, tr);
                get_tr2(tr, TR_flFraction, fraction);
                if (walk && fraction >= 0.999) clear++;
                if (hit && get_tr2(tr, TR_pHit) == body && fraction < 0.999) blocked++;
                new bool:showPanel = !raised && (!finale || k != 1);
                if (decor && ((pev(decor, pev_effects) & EF_NODRAW) == 0) == raised &&
                    ((pev(body, pev_effects) & EF_NODRAW) == 0) == showPanel &&
                    ((pev(g_entranceMap[i], pev_effects) & EF_NODRAW) == 0) == finale) visible++;
            }
        }
        log_amx("BALDI_ENTRANCE_TEST phase=%d clear=%d blocked=%d visible=%d", phase, clear, blocked, visible);
        TestCheck((raised ? clear : blocked) == EXITS * 3,
            raised ? "raised_foyers_allow_walk_and_view_across_all_panels" : "lowered_foyers_block_walk_and_view_across_all_panels");
        TestCheck(visible == EXITS * 3, "entrance_signs_plants_and_center_map_match_phase");
    }
    free_tr2(tr);
    StartRun(g_player);
}
