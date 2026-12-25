const fs = require('node:fs'),
  path = require('node:path'),
  cp = require('node:child_process');
const root = path.resolve(__dirname, '..'),
  workspace = path.resolve(root, '../..');
const python = process.env.BALDI_PYTHON || 'python';
const tools = path.join(root, 'tools'),
  logs = path.join(root, 'logs');
const mapDir = path.join(workspace, 'work/original-map');
const convert = process.argv.includes('--convert');
fs.mkdirSync(logs, { recursive: true });

function run(file, args, name, cwd = workspace) {
  const result = cp.spawnSync(file, args, {
    cwd,
    encoding: 'utf8',
    windowsHide: true,
    maxBuffer: 16 * 1024 * 1024,
  });
  const output = (result.stdout || '') + (result.stderr || '');
  fs.writeFileSync(path.join(logs, name + '.log'), output);
  if (result.error || result.status !== 0 || /\b(?:Error:|LEAK in)/i.test(output))
    throw Error(name + ': ' + (result.error?.message || output.slice(-4000)));
  console.log(name + ': OK');
}

// --convert 会重提原资源，平时只改 Pawn 或 HUD 时跳过这趟长活。
if (convert) {
  for (const task of ['extract-original', 'convert-media', 'convert-scene']) {
    run(python, [path.join(__dirname, task + '.py')], task);
  }
}

if (process.argv.includes('--compile-map') || convert) {
  run(process.execPath, [path.join(__dirname, 'compile-map.cjs')], 'compile-map');
  const bonusArgs = ['-B', path.join(__dirname, 'build-bonus.py'), '--stage-only'];
  if (!convert) bonusArgs.push('--compile-only');
  run(python, bonusArgs, 'build-bonus');
}

function runMapTask(script, logName) {
  run(python, ['-B', path.join(__dirname, script), '--map-dir', mapDir], logName);
}

run(python, [path.join(__dirname, 'export-original-sky.py')], 'export-original-sky');
runMapTask('verify-window-visibility.py', 'window-visibility');
runMapTask('verify-door-collision.py', 'door-collision');
run(python, [path.join(__dirname, 'generate-flow-audio.py')], 'generate-flow-audio');
run(python, [path.join(__dirname, 'generate-ui-font.py')], 'generate-ui-font');
runMapTask('refine-navigation.py', 'refine-navigation');
for (const name of [
  'window-visibility-validation.json',
  'door-collision-validation.json',
  'static-detail-grouping-validation.json',
])
  fs.copyFileSync(path.join(mapDir, name), path.join(logs, name));
const maps = path.join(root, 'mod/cstrike/maps');
fs.mkdirSync(maps, { recursive: true });
for (const ext of ['bsp', 'bnav', 'map', 'wad']) {
  const file = path.join(mapDir, 'baldi_original.' + ext);
  if (!fs.existsSync(file)) throw Error('Missing converted original map: ' + file);
  fs.copyFileSync(file, path.join(maps, 'baldi_original.' + ext));
}

for (const name of ['baldi_door_scene.inc', 'door-scene.json', 'scene-manifest.json']) {
  fs.copyFileSync(path.join(mapDir, name), path.join(__dirname, name));
}

fs.copyFileSync(
  path.join(mapDir, 'navigation-validation.json'),
  path.join(logs, 'navigation-validation.json')
);
fs.copyFileSync(path.join(__dirname, 'scene-manifest.json'), path.join(maps, 'baldi_original.scene.json'));
fs.copyFileSync(
  path.join(logs, 'navigation-validation.json'),
  path.join(maps, 'baldi_original.bnavigation.json')
);
run(
  path.join(tools, 'amxx/amxxpc.exe'),
  [
    path.join(__dirname, 'baldi_original.sma'),
    '-i' + path.join(tools, 'amxx/include'),
    '-o' + path.join(root, 'mod/cstrike/addons/amxmodx/plugins/baldi_original.amxx'),
  ],
  'plugin-compile',
  path.join(tools, 'amxx')
);
run(process.execPath, [path.join(__dirname, 'prepare-down-poses.cjs')], 'prepare-down-poses');
run(process.execPath, [path.join(__dirname, 'ui/build-ui.cjs')], 'native-ui-build');
const developmentFile =
  /^baldi_(?:original|secret|testroom)\.(?:map|wad|log|(?:(?:scene|compile|b?navigation)\.)?json)$/i;
fs.cpSync(path.join(root, 'mod/cstrike'), path.join(root, 'runtime/cstrike'), {
  recursive: true,
  filter: source => !developmentFile.test(path.basename(source)),
});
const runtimeMaps = path.join(root, 'runtime/cstrike/maps');
// Xash 发现地图比加载图新，就拿进游戏的第一帧盖掉它。Windows 复制时会保留旧时间。
for (const map of ['baldi_original', 'baldi_secret', 'baldi_testroom']) {
  const mapTime = fs.statSync(path.join(runtimeMaps, map + '.bsp')).mtimeMs;
  for (const shape of ['4x3', '16x9']) {
    const panel = path.join(root, 'runtime/cstrike/levelshots', map + '_' + shape + '.bmp');
    const installed = new Date(Math.max(Date.now(), Math.ceil(mapTime)));
    fs.utimesSync(panel, installed, installed);
  }
}
// 运行版直接用 BSP 内嵌贴图。留在 mod 的 .map 和 .wad 是给下次改图用的。
for (const file of fs.readdirSync(maps).filter(name => developmentFile.test(name)))
  fs.rmSync(path.join(runtimeMaps, file), { force: true });
fs.rmSync(path.join(root, 'runtime/cstrike/baldi_original.wad'), { force: true });
run(process.execPath, [path.join(__dirname, 'check-port.cjs')], 'static-check');
console.log('Original resource compatibility build assembled.');
