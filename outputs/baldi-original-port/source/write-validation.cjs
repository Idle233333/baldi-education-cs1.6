// 给本次装好的文件留个底，同时记下最近一次引擎实测。旧日志和新文件得分开看。
const fs = require('node:fs'),
  path = require('node:path'),
  crypto = require('node:crypto');
const root = path.resolve(__dirname, '..');

function read(name) {
  return JSON.parse(fs.readFileSync(path.join(root, name), 'utf8'));
}

function artifact(name) {
  const data = fs.readFileSync(path.join(root, name));
  return { file: name, bytes: data.length, sha256: crypto.createHash('sha256').update(data).digest('hex') };
}

const staticCheck = read('logs/static-check.json'),
  engineRun = read('logs/runtime-verification.json');
const story = read('logs/story-quit.json');
// 通关语音得播完才算过。换过插件或音频，旧版退出记录就不能拿来算数。
const storyVerified =
  story.ok &&
  story.code === 0 &&
  !story.signal &&
  story.duration >= story.seconds &&
  Object.entries(story.files).every(([file, hash]) => artifact('runtime/cstrike/' + file).sha256 === hash);
const files = [
  'runtime/cstrike/maps/baldi_original.bsp',
  'runtime/cstrike/maps/baldi_original.bnav',
  'runtime/cstrike/addons/amxmodx/plugins/baldi_original.amxx',
  'runtime/cstrike/menu.dll',
  'runtime/cstrike/cl_dlls/menu.dll',
  'runtime/cstrike/cl_dlls/client.dll',
  'runtime/cstrike/cl_dlls/client_cs16.dll',
  'runtime/cstrike/cl_dlls/menu_cs16.dll',
  ...fs
    .readdirSync(__dirname)
    .filter(n => n === 'baldi_original.sma' || /^baldi_.*\.inc$/.test(n))
    .map(n => 'source/' + n),
  'source/ui/baldi_menu.c',
  'source/ui/baldi_client_proxy.c',
  'source/ui/smoke/native_panel_checks.inc',
  'source/ui/prepare-assets.cjs',
  'source/ui/prepare-hud-sprites.py',
  'source/ui/smoke/mock_ui.c',
  'source/ui/smoke/keypad_checks.inc',
  'source/ui/sprites/manifest.json',
  'source/ui/assets/manifest.json',
  'source/ui/render-preview.c',
  'source/ui/render-preview.py',
  'source/ui/smoke/pause_checks.inc',
  'source/ui/previews/pause.png',
  'source/ui/previews/pause-wide.png',
  ...fs
    .readdirSync(path.join(root, 'runtime/cstrike/sprites/baldi_original/ui'))
    .filter(n => n.endsWith('.spr'))
    .map(n => 'runtime/cstrike/sprites/baldi_original/ui/' + n),
];
files.push(
  'source/convert-scene.py',
  'source/refine-navigation.py',
  'source/check-port.cjs',
  'source/check-startup.cjs',
  'source/compile-map.cjs',
  'source/export-original-sky.py',
  'source/verify-window-visibility.py',
  'source/sky-conversion.json',
  ...['rt', 'bk', 'lf', 'ft', 'up', 'dn'].map(
    side => 'runtime/cstrike/gfx/env/baldi_original' + side + '.tga'
  )
);
files.push(
  'source/prepare-down-poses.cjs',
  'source/ui/smoke/original_stub.c',
  'runtime/cstrike/sprites/baldi_original/baldi.spr',
  ...fs
    .readdirSync(path.join(root, 'runtime/cstrike/sprites/baldi_original/down'))
    .filter(n => n.endsWith('.spr'))
    .map(n => 'runtime/cstrike/sprites/baldi_original/down/' + n)
);
files.push(
  'runtime/cstrike/autoexec.cfg',
  'runtime/cstrike/baldi_controls.cfg',
  'source/launch.cjs',
  'LAUNCH.cmd'
);
files.push(
  'source/build-bonus.py',
  'source/build-port.cjs',
  'source/ui/smoke/classic_checks.inc',
  'source/ui/smoke/stamina_checks.inc',
  'runtime/cstrike/maps/baldi_secret.bsp',
  'runtime/cstrike/maps/baldi_testroom.bsp',
  ...fs
    .readdirSync(path.join(root, 'runtime/cstrike/sprites/baldi_original/bonus'))
    .filter(n => n.endsWith('.spr'))
    .map(n => 'runtime/cstrike/sprites/baldi_original/bonus/' + n)
);
files.push(
  'source/ui/loading.h',
  'source/ui/load-fallback.c',
  'source/ui/build-ui.cjs',
  'runtime/cstrike/gfx/lambda.bmp',
  'runtime/cstrike/gfx/baldi_original/ui/warning.png',
  ...staticCheck.loading.bitmapPaths.map(p => 'runtime/cstrike/' + p),
  ...Array.from(
    { length: 48 },
    (_, i) => 'runtime/cstrike/gfx/baldi_original/ui/spin' + String(i).padStart(4, '0') + '.png'
  )
);
const staticCollision = read('logs/static-collision-validation.json'),
  grouping = read('logs/static-detail-grouping-validation.json');
const furniture = read('logs/furniture-validation.json'),
  routes = read('logs/school-paths-validation.json');
files.push(
  'source/locker_solids.py',
  'source/furniture_hulls.py',
  'source/verify-furniture.py',
  'source/verify-school-paths.py'
);
const installedBsp = fs.readFileSync(path.join(root, 'runtime/cstrike/maps/baldi_original.bsp'));
// 储物柜和桌椅的碰撞检查认的是 BSP 里的数据块。换了图，旧报告得作废。
for (const [index, hash] of Object.entries(staticCollision.collision_lump_sha256 || {})) {
  const i = Number(index),
    offset = installedBsp.readInt32LE(4 + i * 8),
    bytes = installedBsp.readInt32LE(8 + i * 8);
  if (
    crypto
      .createHash('sha256')
      .update(installedBsp.subarray(offset, offset + bytes))
      .digest('hex') !== hash
  )
    throw Error('Collision verification does not match installed BSP lump ' + i);
}

const geometry = read('logs/window-visibility-validation.json'),
  doors = read('logs/door-collision-validation.json'),
  compile = read('logs/compile-window-report.json');
const uiLog = fs.readFileSync(path.join(root, 'logs/native-ui-build.log'), 'utf8');
const clientMtime = fs.statSync(path.join(root, 'runtime/cstrike/cl_dlls/client.dll')).mtime;
const enginePredatesClient = Date.parse(engineRun.launch.started) < clientMtime.getTime();
const report = {
  validatedAt: new Date().toISOString(),
  validation:
    'Static resource validation and explicit native-engine regression; no automated manual playthrough or UI control.',
  staticCheck: {
    ok: staticCheck.ok,
    sprites: staticCheck.sprites.length,
    sounds: staticCheck.sounds.length,
    map: staticCheck.map,
    exteriorDoors: staticCheck.exteriorDoors,
    bonusMaps: staticCheck.bonusMaps,
    loading: staticCheck.loading,
    report: 'logs/static-check.json',
  },
  nativeUi: {
    rightClickChecks: 15,
    renderChecks: 19,
    captureChecks: 5,
    classicChecks: 23,
    loadingChecks: 11,
    keypadAndInventoryChecks: 120,
    keypad: staticCheck.keypad,
    staminaAndEscapeChecks: 82,
    nativeBuyChecks: 40,
    pauseChecks: 37,
    pause: staticCheck.pause,
    passed:
      staticCheck.pause?.buttons === 2 &&
      (uiLog.match(/PASS classic pause: 37 checks/g) || []).length === 2 &&
      staticCheck.keypad?.buttons === 13 &&
      (uiLog.match(/PASS keypad and inventory: 120 checks/g) || []).length === 2 &&
      (uiLog.match(/PASS stamina and escape HUD: 82 checks/g) || []).length === 2 &&
      (uiLog.match(/PASS native buy forwarding: 40 checks/g) || []).length === 2 &&
      /PASS loading: 11 checks/.test(uiLog) &&
      (uiLog.match(/PASS classic scenes: 23 checks/g) || []).length === 2 &&
      /PASS right-click delivery: 15 checks/.test(uiLog) &&
      /PASS native render regression: 19 checks/.test(uiLog) &&
      /PASS capture sequence: 5 checks/.test(uiLog),
    report: 'logs/native-ui-build.log',
    previews: 'source/ui/previews',
  },
  nativeEngine: {
    ok: engineRun.ok,
    enginePredatesClient,
    clientBuiltAt: clientMtime.toISOString(),
    test: engineRun.nativeTest,
    checks: engineRun.checks,
    errors: engineRun.errors,
    launch: engineRun.launch,
    report: 'logs/runtime-verification.json',
  },
  storyExit: {
    ok: storyVerified,
    report: 'logs/story-quit.json',
    voiceSeconds: story.seconds,
    exitAfterSeconds: story.duration,
    exitCode: story.code,
  },
  mapGeometry: {
    ok:
      geometry.all_valid &&
      doors.all_valid &&
      compile.ok &&
      staticCollision.ok &&
      grouping.non_locker_brushes_preserved &&
      grouping.rebuilt_locker_fronts === 236 &&
      grouping.world_doors_windows_other_entities_unchanged &&
      grouping.all_static_groups_solid_and_untranslated &&
      furniture.errors === 0 &&
      furniture.colliders === 222 &&
      routes.reached === staticCheck.map.nodes &&
      routes.edges === staticCheck.map.edges &&
      routes.books.length === 7 &&
      routes.exits.length === 4,
    staticCollision: 'logs/static-collision-validation.json',
    grouping: 'logs/static-detail-grouping-validation.json',
    furniture: 'logs/furniture-validation.json',
    routes: 'logs/school-paths-validation.json',
    visibility: 'logs/window-visibility-validation.json',
    doors: 'logs/door-collision-validation.json',
    compile: 'logs/compile-window-report.json',
    sky: 'source/sky-conversion.json',
  },
  provenance: [
    'original/provenance.json',
    'extracted/manifest.json',
    'media-conversion.json',
    'source/math-ui-layout.json',
    'source/original-fonts/comic-glyphs.json',
  ],
  artifacts: files.map(artifact),
  knownLimits: [
    'The original loading animation holds on a frame while Xash synchronously loads a BSP.',
    'Unity NavMesh and GoldSrc hull edge behaviour differ.',
    'The separate Secret recording still returns to the menu. Only its trigger and duration were checked.',
    'Visual appearance, controls and complete manual playthrough require user testing.',
  ],
};
fs.writeFileSync(path.join(__dirname, 'plugin-validation.json'), JSON.stringify(report, null, 2));
console.log(
  JSON.stringify(
    {
      static: staticCheck.ok,
      runtime: engineRun.ok,
      mapGeometry: report.mapGeometry.ok,
      artifacts: report.artifacts.length,
    },
    null,
    2
  )
);
process.exitCode =
  staticCheck.ok && engineRun.ok && report.nativeUi.passed && report.mapGeometry.ok && storyVerified ? 0 : 1;
