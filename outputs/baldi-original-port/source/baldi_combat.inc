// 学校只有一层，倒地时把站姿第一帧平铺在地板上，稍微抬高一点，免得和地板抢着画。
// down/ 里的双面贴图朝下，原图的颜色、分辨率都没动。
DownModel(const model[], result[], length)
{
    new fileStart = contain(model, "baldi_original/") + strlen("baldi_original/");
    formatex(result, length, "sprites/baldi_original/down/%s", model[fileStart]);
}

SetDownPose(art, const Float:origin[3], const model[], Float:scale)
{
    new posePath[96], Float:floorPos[3], Float:angles[3], Float:viewer[3];
    DownModel(model, posePath, charsmax(posePath));
    CopyVec(origin, floorPos);
    floorPos[2] = 1.5;
    pev(g_player, pev_origin, viewer);
    angles[0] = 90.0;
    angles[1] = floatatan2(floorPos[1] - viewer[1], floorPos[0] - viewer[0], degrees);
    entity_set_model(art, posePath);
    set_pev(art, pev_angles, angles);
    set_pev(art, pev_scale, scale);
    set_pev(art, pev_frame, 0.0);
    set_pev(art, pev_effects, EF_NOINTERP);
    entity_set_origin(art, floorPos);
}

// 挥手那张图宽 142 像素，正中是第 71 列，绿毛衣却在第 107 列。
// 贴图跟着视角转，命中框也得往屏幕右边偏。别让巴迪拿透明边挡子弹。
TutorShotBounds(bool:shooting)
{
    new Float:mins[3] = { -16.0, -16.0, -49.0 }, Float:maxs[3] = { 16.0, 16.0, 49.0 };
    if (shooting) {
        new Float:view[3], Float:right[3];
        pev(g_player, pev_v_angle, view);
        view[0] = view[2] = 0.0;
        angle_vector(view, ANGLEVECTOR_RIGHT, right);
        for (new axis = 0; axis < 2; axis++) {
            new Float:offset = right[axis] * 36.0 * g_flowTutorScale;
            mins[axis] += offset;
            maxs[axis] += offset;
        }
    }
    entity_set_size(g_tutor, mins, maxs);
    NpcSetSolid(g_tutor, shooting ? SOLID_BBOX : SOLID_NOT);
}

// 开枪那一刻才让平时不挡路的角色参与射线检测。
// CS 会算穿透，同一枪可能再扫到刚才那个人。每人占一位，巴迪的两副面孔共用最低位。
new g_shotHits;
public SchoolShotBegin(weapon)
{
    if (g_shotWeapon || !g_player || pev(weapon, pev_owner) != g_player || !BaldiCanAct(g_player)) return HAM_IGNORED;
    g_shotWeapon = weapon;
    g_shotHits = 0;
    DoorShotBegin();
    NpcShotBegin();
    if (g_aggressive && !g_teacherDown && is_valid_ent(g_teacher)) NpcSetSolid(g_teacher, SOLID_BBOX);
    if (!g_aggressive && !g_teacherDown && is_valid_ent(g_tutor)) TutorShotBounds(true);
    return HAM_IGNORED;
}

public SchoolShotEnd(weapon)
{
    if (weapon != g_shotWeapon) return HAM_IGNORED;
    if (is_valid_ent(g_teacher)) NpcSetSolid(g_teacher, SOLID_NOT);
    if (!g_aggressive && is_valid_ent(g_tutor)) TutorShotBounds(false);
    NpcShotEnd();
    DoorShotEnd();
    g_shotWeapon = 0;
    return HAM_IGNORED;
}

bool:SchoolHit(ent, attacker, Float:damage, bits)
{
    if (!ent || !g_player) return false;
    new bool:isTeacher = ent == g_teacher || ent == g_tutor;
    new hitBit = 1;
    if (!isTeacher) {
        new npc;
        while (npc < NPC_COUNT && ent != g_npc[npc]) npc++;
        if (npc == NPC_COUNT) return false;
        hitBit = 2 << npc;
    }
    if (!(bits & DMG_BULLET) || damage <= 0.0 || !BaldiCanAct(attacker) || g_doorStoppedShot) return true;
    if (g_shotWeapon) {
        if (g_shotHits & hitBit) return true;
        g_shotHits |= hitBit;
        // 原生子弹打在贴图上，连着两枪的伤害也能差一截。
        // 这里按命中次数折算，换枪接着攒。AWP 只要一枪，直接放学。
        new gear = GearIndex(cs_get_weapon_id(g_shotWeapon));
        if (gear) damage = ACTOR_KO_DAMAGE / float(g_gearHits[gear]);
    }
    if (!isTeacher) return HitNpc(ent, attacker, damage);
    if (g_teacherDown || ent != (g_aggressive ? g_teacher : g_tutor)) return true;
    g_teacherDamage += damage;
    if (g_teacherDamage >= ACTOR_KO_DAMAGE) {
        g_teacherDown = true;
        AwardSchoolKO(attacker);
        g_teacherReviveAt = BaldiNow() + ACTOR_REVIVE_SECONDS;
        new Float:pos[3];
        pev(ent, pev_origin, pos);
        pos[2] = 37.0;
        set_pev(g_tutor, pev_effects, EF_NODRAW);
        set_pev(g_teacher, pev_takedamage, DAMAGE_NO);
        NpcSetSolid(g_teacher, SOLID_NOT);
        entity_set_origin(g_teacher, pos);
        SetDownPose(g_art, pos, BALDI_MODEL, g_baldiScale);
    } else if (g_aggressive) {
        HearPlayer();
        g_stunned = floatmax(g_stunned, BaldiNow() + 0.22);
    }
    return true;
}

ReviveTeacher(Float:now)
{
    // 老师躺着的时候，玩家照样能答题。起身再看一眼进度，别追到一半又挥手欢迎。
    // 开场和追逐共用一个复活计时器。
    new Float:pos[3];
    if (g_aggressive) {
        if (!FindRevivePoint(g_teacher, pos)) return;
    } else {
        CopyVec(g_baldiSpawn, pos);
    }
    g_teacherDown = false;
    g_teacherReviveAt = 0.0;
    g_teacherDamage = 0.0;
    g_nextRoute = 0.0;
    g_nextDoor = 0.0;
    g_moveUntil = 0.0;
    g_hearPriority = 0.0;
    g_nextSlap = now + 0.8;
    g_slapStart = now - 0.2;
    g_stunned = now;
    entity_set_origin(g_teacher, pos);
    set_pev(g_teacher, pev_health, 100000.0);
    set_pev(g_teacher, pev_takedamage, DAMAGE_AIM);
    NpcSetSolid(g_teacher, SOLID_NOT);
    entity_set_model(g_art, BALDI_MODEL);
    set_pev(g_art, pev_angles, g_zero);
    set_pev(g_art, pev_scale, g_baldiScale);
    set_pev(g_art, pev_effects, g_aggressive ? 0 : EF_NODRAW);
    UpdateArt(pos, 0.0);
    if (!g_aggressive && is_valid_ent(g_tutor)) {
        g_tutorStart = now;
        set_pev(g_tutor, pev_frame, 0.0);
        set_pev(g_tutor, pev_effects, 0);
    }
}

public TeacherTraceAttack(ent, attacker, Float:damage, Float:direction[3], trace, bits)
{
    // 这枪算过了。拦下 TraceAttack，免得引擎再排一次伤害。
    return SchoolHit(ent, attacker, damage, bits) ? HAM_SUPERCEDE : HAM_IGNORED;
}

public TeacherTakeDamage(ent, inflictor, attacker, Float:damage, bits)
{
    if (!SchoolHit(ent, attacker, damage, bits)) return HAM_IGNORED;
    SetHamReturnInteger(0);
    return HAM_SUPERCEDE;
}
