// 看引擎和 UI 两份日志核对上回自测。这里只读游戏日志，不会启动游戏。
const fs = require('node:fs'),
  path = require('node:path');
const root = path.resolve(__dirname, '..');
const file = path.join(root, 'runtime/baldi-original.log');
const text = fs.existsSync(file) ? fs.readFileSync(file, 'utf8') : '';
const lines = text.split(/\r?\n/);
const evidence = lines.filter(s =>
  /BALDI_AWP|BALDI_ESCAPE|BALDI_BONUS|BALDI_TEST|BALDI_SIZE|BALDI_IMPACT|BALDI_CAPTURE|BALDI_BLOCK|BALDI_REVIVE|BALDI_EXIT_HULL|BALDI_ENTRANCE|Host_EndGame|Original door states initialized|BaldiUI|BALDI_UI|GL_RENDERER:|CS16Client.*initialized|Original school scene:|BALDI_STATUS/.test(
    s
  )
);
const errors = lines.filter(s =>
  /Could not load model|Could not load sound|missing textures file|couldn't load.*(?:sky|gfx\/env)|could not load.*(?:sky|gfx\/env)|missing.*(?:sky|gfx\/env)|Host_Error|Sys_Error|Run time error|Plugin.*failed to load|Invalid navigation file|BALDI_BONUS invalid map|BALDI_TEST FAIL|SZ_GetSpace: overflow/i.test(
    s
  )
);
const weapons = [
  ...text.matchAll(/native_weapon=(\S+) id=(\d+)(?: entity=-?\d+)? clip=(-?\d+) reserve=(-?\d+)/g),
].map(m => ({ name: m[1], id: +m[2], clip: +m[3], reserve: +m[4] }));
const nativeTest = [...text.matchAll(/BALDI_TEST_RESULT checks=(\d+) failures=(\d+)/g)].at(-1);
const uiFile = path.join(root, 'runtime/baldi-ui.log');
const ui = fs.existsSync(uiFile) ? fs.readFileSync(uiFile, 'utf8') : '';
const uiEvidence = ui.split(/\r?\n/).filter(Boolean);
const menuAssets = [...ui.matchAll(/UI_VidInit title=1 textures=(\d+)\/(\d+)/g)];
const hudAssets = [...ui.matchAll(/HUD_VidInit forwarded sprites=(\d+)\/(\d+)/g)];
// 同一个检查有时要连过好几次。比如四扇门都得能当最后的出口，
// 不能南门能开就给整所学校打勾。
const passed = label => text.includes('BALDI_TEST PASS ' + label);
const passCount = label => text.split('BALDI_TEST PASS ' + label).length - 1;

const checks = {
  doors: passed('all_original_door_states_loaded'),
  nativeFlowTest: !!nativeTest && +nativeTest[1] >= 30 && +nativeTest[2] === 0,
  graphics: /Setting up renderer|GL_RENDERER:/.test(text) && hudAssets.some(m => m[1] === m[2]),
  client: ui.includes('Initialize returned success') && ui.includes('HUD_Init BaldiUI hooked'),
  originalScene: /BALDI_STATUS.*nav_nodes=[1-9]\d*/.test(text),
  alive: /BALDI_STATUS.*alive=1/.test(text),
  primary: weapons.some(w => /weapon_(ak47|awp)$/.test(w.name) && w.clip > 0),
  pistol: weapons.some(w => w.name === 'weapon_usp' && w.clip > 0),
  knife: weapons.some(w => w.name === 'weapon_knife'),
  nativeShop:
    passCount('buy_real_showmenu_and_submenu') === 8 &&
    [
      'buy_classic_school_shop',
      'buy_insufficient_funds_no_charge',
      'buy_native_pistol_650',
      'buy_reward_credits_same_account',
      'buy_native_flash_200',
      'buy_native_rifle_3100',
      'buy_native_machinegun_5750',
      'buy_free_refill_uses_purchased_slots',
      'buy_free_preset_keeps_purchases',
      'buy_slot10_cancel',
      'buy_free_ak_preset_after_awp',
      'buy_native_awp_4750',
      'buy_modal_cancels_and_blocks_reentry',
    ].every(passed),
  activeGear: passCount('gear_active_after_switch') === 9 && passed('gear_utility_equipped'),
  nativeGrenades: ['gear_native_flash_reached_actor', 'gear_native_smoke_breaks_sight'].every(passed),
  equipment:
    passCount('gear_keeps_one_primary_one_secondary_with_reserve') === 9 &&
    passCount('gear_native_single_shot_and_hit_meter') === 9,
  utility: [
    'gear_native_utility_preserves_other_slots',
    'gear_flash_dazes_for_three_seconds',
    'gear_smoke_only_blocks_visual_detection',
    'gear_restart_clears_utility',
  ].every(passed),
  account:
    passCount('npc_reward_exactly_once') === 6 &&
    [
      'tutor_reward_exactly_once',
      'teacher_reward_exactly_once',
      'new_run_resets_account',
      'reward_rearms_once_after_revival',
    ].every(passed),
  safeMovement: [
    'door_waits_until_player_clears_threshold',
    'first_prize_wall_slowdown_releases_player',
    'closed_gate_blocks_overlapping_npc_contact',
    'teacher_does_not_catch_outside_original_trigger',
    'playtime_cooldown_expiry_requires_reentry',
  ].every(passed),
  wallLighting: passed('wall_texture_overbright_disabled_in_game'),
  bullyRecovery: [
    'downed_bully_releases_empty_inventory_player',
    'bully_recovers_without_spawning_inside_standing_player',
  ].every(passed),
  exitPanels: [0, 1, 2, 3].every(phase =>
    text.includes(
      'BALDI_ENTRANCE_TEST phase=' +
        phase +
        (phase % 2 ? ' clear=0 blocked=12' : ' clear=12 blocked=0') +
        ' visible=12'
    )
  ),
  finalExitHulls:
    passCount('final_exit_wins_at_actual_hull_contact') === 4 &&
    passed('final_exit_test_restores_playable_run'),
  bullyBlocking: [
    'bully_collision_box_sent_to_client_prediction',
    'empty_inventory_player_walk_stops_at_bully',
    'bully_takes_one_item_during_continuous_contact_and_lets_player_walk_through',
    'revived_bully_blocks_without_trapping_player_or_triggering_immediate_punishment',
  ].every(passed),
  revival: [
    'notebook_freezes_actor_revival_clock',
    'npc_revival_deadlines_are_independent',
    'revived_tutor_does_not_start_chase',
    'tutor_knockdown_recovers_as_single_pursuer_after_story_change',
    'all_seven_inert_before_real_thirty_second_deadline',
    'all_seven_revive_after_real_thirty_seconds',
  ].every(passed),
  doorBreakage: [
    'one_book_native_shot_leaves_gate_intact',
    'native_shot_breaks_unlocked_swing_door',
    'two_books_allow_breaking_all_23_doors_including_locked_panels',
    'new_run_restores_door_panels_and_initial_locks',
  ].every(passed),
  principalPassage: [
    'principal_crosses_locked_gate_without_unlocking_or_remote_detention',
    'principal_detains_after_crossing_locked_gate',
  ].every(passed),
  actorKnockdown: [
    'one_magazine_floors_teacher_and_removes_collision',
    'downed_teacher_cannot_capture_or_resume_animation',
    'native_shot_hits_visible_principal_then_restores_walkthrough',
    'downed_npcs_stay_inert_on_player_contact_and_subsequent_fire',
    'restart_restores_all_six_npcs',
  ].every(passed),
  captureOrder:
    /BALDI_CAPTURE face [\s\S]*BALDI_CAPTURE death .*deadflag=[1-9].*sequence=[1-9][\s\S]*BALDI_CAPTURE menu [\s\S]*Host_EndGame: disconnected/.test(
      text
    ),
  captureDraw: /draw L1 capture face[\s\S]*draw L2 native death[\s\S]*original main menu audio started/.test(
    ui
  ),
  proxyEntry: ui.includes('F installed proxy callbacks'),
  escapeRoutes:
    ['South', 'West', 'North', 'East'].every(
      side => text.includes('BALDI_ESCAPE open=' + side) && text.includes('BALDI_ESCAPE finish=' + side)
    ) &&
    [
      'outer_door_clear_at_win_trigger',
      'raised_foyer_passes_real_player_hull',
      'final_door_opens_before_winning',
      'closed_exterior_is_actual_blocker',
    ].every(label => passCount(label) === 4),
  escapeHud: ui.includes('draw Results') && passed('endless_does_not_start_escape'),
  fliparoo: ui.includes('draw Fliparoo camera') && passed('fliparoo_survives_quiz_and_counts_wrong'),
  testRoom:
    ui.includes('draw TestRoom scene') &&
    [
      'typed_31718_requests_testroom',
      'testroom_spawn_one_static_one_moving',
      'testroom_visible_player_becomes_target',
    ].every(passed),
  secret:
    ui.includes('draw Secret scene') &&
    [
      'all_wrong_last_exit_requests_secret',
      'secret_spawn_recording_waits_for_approach',
      'secret_aimed_click_opens_door',
      'secret_human_hull_crosses_open_door',
      'secret_door_waits_until_clear',
      'secret_recording_once_and_door_recloses',
    ].every(passed),
  rare: /draw L2 native death[\s\S]*draw rare 1x[\s\S]*draw rare 5x red[\s\S]*original main menu audio started/.test(
    ui
  ),
  awpOneHit:
    ['awp_primary_available', 'awp_one_hit_tutor', 'awp_one_hit_chasing_teacher'].every(passed) &&
    passCount('awp_one_hit_visible_npc') === 6 &&
    [0, 1, 2, 3, 4, 5].every(i => text.includes('BALDI_AWP npc=' + i + ' down=1 spent=' + (3 + i))),
  tutorAim:
    passed('spawn_crosshair_hits_visible_tutor_shirt') && passed('tutor_clear_margin_does_not_stop_bullets'),
  loadingScreen:
    /draw startup WarningScreen[\s\S]*draw LOAD story[\s\S]*LOAD map queued[\s\S]*draw first H branch/.test(
      ui
    ) && ui.includes('draw LOAD changelevel'),
  loadingAudio: !ui
    .slice(ui.indexOf('draw LOAD story'), ui.indexOf('draw rare 5x red'))
    .includes('original main menu audio started'),
  nativeMenuServices: ui.includes('native CS menu services initialized'),
  movement: passed('opening_wasd_movement_unfrozen') && passed('opening_movement_speed_positive'),
  baldiDimensions: [
    'scene_long_decimal_scale_parses_without_overflow',
    'scene_long_decimal_anchor_parses_without_overflow',
    'chasing_baldi_uses_original_tutor_scale',
    'chasing_baldi_keeps_original_vertical_anchor',
    'chasing_baldi_sprite_stays_below_original_ceiling',
    'chasing_baldi_draws_only_the_scaled_art',
    'all_five_chase_and_ruler_frames_keep_original_size',
  ].every(passed),
  originalMenu: menuAssets.some(m => +m[1] > 0 && m[1] === m[2]),
  originalHudAssets: hudAssets.some(m => +m[1] > 0 && m[1] === m[2]),
  inventoryDraw: ui.includes('draw first H branch'),
  mathDraw: ui.includes('draw first M branch'),
  pauseDraw: ui.includes('draw first P branch'),
  serverHudMessages: ['H', 'M', 'J'].every(type => ui.includes('received first ' + type)),
};
const gear = lines.filter(line => /BALDI_(?:GEAR|BUY) /.test(line));
const report = {
  checkedAt: new Date().toISOString(),
  checks,
  errors,
  weapons,
  gear,
  evidence,
  uiEvidence,
  nativeTest: nativeTest ? { checks: +nativeTest[1], failures: +nativeTest[2] } : null,
  launch: JSON.parse(fs.readFileSync(path.join(root, 'logs/launch.json'), 'utf8')),
  ok: !errors.length && Object.values(checks).every(Boolean),
  playTest:
    'Native command-level regression executed; no automated control/appearance/manual-playthrough test',
};
fs.writeFileSync(path.join(root, 'logs/runtime-verification.json'), JSON.stringify(report, null, 2));
console.log(JSON.stringify({ ok: report.ok, checks, errors, weapons }, null, 2));
process.exitCode = errors.length ? 1 : report.ok ? 0 : 2;
