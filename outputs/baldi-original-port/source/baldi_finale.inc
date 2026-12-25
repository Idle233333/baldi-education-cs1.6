// 原版 AmbienceScript 会挑一个 NPC 的随机目的地，在那里放一段环境音。
new const g_ambientFiles[][] = {
    "baldi_original/npc/fret.wav", "baldi_original/npc/dulcimer.wav",
    "baldi_original/npc/noise.wav", "baldi_original/npc/creepy_sound.wav",
    "baldi_original/npc/tone.wav"
};
new const Float:g_ambientSecs[] = { 1.046, 5.389, 6.596, 15.701, 17.742 };
new Float:g_ambienceUntil;

TryAmbience(const Float:target[3])
{
    if (!g_aggressive || !BaldiCanAct(g_player) || get_gametime() < g_ambienceUntil ||
        floatround(random_float(0.0, 49.0)) != 0) return;
    new clipIndex = floatround(random_float(0.0, float(sizeof g_ambientFiles - 1)));
    engfunc(EngFunc_EmitAmbientSound, 0, target, g_ambientFiles[clipIndex], 1.0, ATTN_NORM, 0, PITCH_NORM);
    g_ambienceUntil = get_gametime() + g_ambientSecs[clipIndex];
}

// 四对外门取自原场景的 SwingDoor0。别和校内 23 扇门、每个门厅的三块升降板混了。
new bool:g_finale, g_finalExit = -1, g_openExit = -1;
new g_outerDoor[EXITS], g_outerOpenArt[EXITS];
new const g_outerIds[EXITS] = { 2183, 5156, 1115, 1180 };
new const g_exitSide[EXITS][] = { "South", "West", "North", "East" };
new const Float:g_exitDir[EXITS] = { -1.0, -1.0, 1.0, 1.0 };

InitOuterDoors()
{
    for (new i = 0; i < EXITS; i++) {
        new name[64], model[32], openTemplate, Float:templateCenter[3], Float:offset[3];
        formatex(name, charsmax(name), "original_masked_%d", g_outerIds[i]);
        g_outerDoor[i] = find_ent_by_tname(0, name);
        // 借一扇同方向、同尺寸的开门模型，按两扇门中心的差值平移。
        openTemplate = find_ent_by_tname(0,
            g_entranceAxis[i] ? "original_door_7395_open" : "original_door_6065_open");
        if (!g_outerDoor[i] || !openTemplate) {
            set_fail_state("Original exit door not found");
            return;
        }
        pev(openTemplate, pev_model, model, charsmax(model));
        get_brush_entity_origin(openTemplate, templateCenter);
        get_brush_entity_origin(g_outerDoor[i], offset);
        for (new k = 0; k < 3; k++) offset[k] -= templateCenter[k];
        new openArt = create_entity("func_illusionary");
        if (!openArt) {
            set_fail_state("Cannot allocate open exit art");
            return;
        }
        entity_set_model(openArt, model);
        DispatchSpawn(openArt);
        set_pev(openArt, pev_solid, SOLID_NOT);
        set_pev(openArt, pev_skin, -1);
        set_pev(openArt, pev_rendermode, kRenderTransAlpha);
        entity_set_origin(openArt, offset);
        DoorVisibility(openArt, false);
        g_outerOpenArt[i] = openArt;
    }
}

SetExterior(i, bool:open)
{
    new door = g_outerDoor[i];
    if (!door || !is_valid_ent(door)) return;
    DoorVisibility(door, !open);
    DoorVisibility(g_outerOpenArt[i], open);
    set_pev(door, pev_solid, open ? SOLID_NOT : SOLID_BSP);
    entity_set_origin(door, g_zero);
}

ResetFinale()
{
    g_ambienceUntil = 0.0;
    g_finale = false;
    g_finalExit = -1;
    g_openExit = -1;
    for (new i = 0; i < EXITS; i++) SetExterior(i, false);
}

BeginFinale()
{
    if (g_finale || g_mode || g_collected != BOOKS) return;
    g_finale = true;
    for (new i = 0; i < EXITS; i++) DoorsSetEntrance(g_flowEntranceIds[i], true);
    log_amx("BALDI_ESCAPE notebooks=7 mode=story lobbies=4");
}

bool:TouchesFoyer(const Float:pos[3], i)
{
    // 肩膀蹭到门厅就算进去了，等人站到正中间会漏判。
    new Float:mins[3], Float:maxs[3];
    pev(g_player, pev_mins, mins);
    pev(g_player, pev_maxs, maxs);
    for (new k = 0; k < 3; k++)
        if (pos[k] + maxs[k] < g_flowNearExitMins[i][k] || pos[k] + mins[k] > g_flowNearExitMaxs[i][k])
            return false;
    return true;
}

OpenLastExit(const Float:pos[3], i)
{
    if (g_openExit == i || g_finalExit != i) return;
    new axis = g_entranceAxis[i];
    // 先按朝向统一正负，门内是正数，过了门才是负数。
    new Float:depth = (g_exitPos[i][axis] - pos[axis]) * g_exitDir[i];
    if (depth > 110.0 || depth < -32.0 || floatabs(pos[1 - axis] - g_exitPos[i][1 - axis]) > 80.0) return;
    g_openExit = i;
    SetExterior(i, true);
    emit_sound(g_outerDoor[i], CHAN_BODY, g_doorSounds[2], VOL_NORM, ATTN_NORM, 0, PITCH_NORM);
    log_amx("BALDI_ESCAPE open=%s depth=%.2f", g_exitSide[i], depth);
}

bool:CrossedLastExit(const Float:pos[3], i)
{
    // 1st Prize 推得太猛，两个 tick 之间就能把人送过触发区。已经过线也算赢。
    new axis = g_entranceAxis[i];
    return g_openExit == i && (pos[axis] - g_exitPos[i][axis]) * g_exitDir[i] >= 0.0 &&
        floatabs(pos[1 - axis] - g_exitPos[i][1 - axis]) <= 80.0;
}
