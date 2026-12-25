// 只在地图工作目录编译，别碰游戏当前用的 BSP。
'use strict';
const fs = require('node:fs'),
  path = require('node:path'),
  os = require('node:os'),
  cp = require('node:child_process');
const root = path.resolve(__dirname, '..'),
  workspace = path.resolve(root, '../..');
const mapDirArg = process.argv.find(a => a.startsWith('--map-dir='))?.slice(10);
const mapDir = mapDirArg ? path.resolve(mapDirArg) : path.join(workspace, 'work/original-map'),
  logs = mapDirArg ? path.join(mapDir, 'logs') : path.join(root, 'logs');
const map = path.join(mapDir, 'baldi_original.map');
const threads = Number(
  process.argv.find(a => a.startsWith('--threads='))?.split('=')[1] || Math.min(4, os.availableParallelism())
);
const from = process.argv.find(a => a.startsWith('--from='))?.slice(7);
if (!Number.isInteger(threads) || threads < 1 || threads > 16) throw Error('Invalid thread count');
const report = {
  createdAt: new Date().toISOString(),
  purpose: 'Original scene windows, sky and connected wall surfaces',
  threads,
  stages: [],
};
const reportFile = path.join(logs, 'compile-window-report.json');
// --from 指定的步骤也要重跑，旧报告只留它前面已经跑过的部分。
if (from) {
  const old = JSON.parse(fs.readFileSync(reportFile, 'utf8'));
  const restartAt = old.stages.findIndex(stage => stage.exe === from);
  if (restartAt < 0) throw Error('Resume stage missing');
  report.stages = old.stages.slice(0, restartAt);
  report.resumedFrom = from;
}

fs.mkdirSync(logs, { recursive: true });
const wad = path.join(mapDir, 'baldi_original.wad').replaceAll('\\', '/');
fs.writeFileSync(map, fs.readFileSync(map, 'utf8').replace(/"wad"\s+"[^"]*"/, '"wad" "' + wad + '"'));
const python = process.env.BALDI_PYTHON || 'python';
let reached = !from;
for (const [exe, args] of [
  ['sdHLCSG_x64.exe', ['-wadinclude', 'baldi_original']],
  ['sdHLBSP_x64.exe', []],
  ['sdHLVIS_x64.exe', ['-fast']],
  ['sdHLRAD_x64.exe', ['-ambient', '1', '1', '1', '-bounce', '0', '-fast']],
]) {
  if (!reached) {
    if (exe !== from) continue;
    reached = true;
  }
  const commandArgs = ['-console', '0', '-threads', String(threads), ...args, map];
  const start = Date.now();
  console.log('START ' + exe);
  const result = cp.spawnSync(path.join(root, 'tools/sdhlt', exe), commandArgs, {
    cwd: mapDir,
    encoding: 'utf8',
    windowsHide: true,
    maxBuffer: 64 * 1024 * 1024,
  });
  const output = (result.stdout || '') + (result.stderr || '');
  const log = path.join(logs, 'map-' + exe.replace('_x64.exe', '') + '-windows.log');
  fs.writeFileSync(log, output);
  const passed = !result.error && result.status === 0 && !/\b(?:Error:|LEAK in)/i.test(output);
  report.stages.push({
    exe,
    args: commandArgs,
    exitCode: result.status,
    seconds: (Date.now() - start) / 1000,
    passed,
    log: path.relative(root, log),
    error: result.error?.message,
  });
  report.ok = report.stages.length === 4 && report.stages.every(s => s.passed);
  fs.writeFileSync(reportFile, JSON.stringify(report, null, 2) + '\n');
  console.log(JSON.stringify(report.stages.at(-1)));
  if (!passed) {
    console.error(output.slice(-5000));
    process.exit(1);
  }
  if (exe === 'sdHLBSP_x64.exe') {
    const bsp = fs.readFileSync(path.join(mapDir, 'baldi_original.bsp'));
    const models = bsp.readInt32LE(4 + 14 * 8);
    const worldFaces = bsp.readInt32LE(models + 60),
      vertices = bsp.readInt32LE(8 + 3 * 8) / 12;
    const text = fs.readFileSync(path.join(mapDir, 'baldi_original.prt'), 'utf8'),
      portals = Number(text.trim().split(/\s+/)[1]);
    if (worldFaces > 32768 || vertices > 65535 || portals > 32768)
      throw Error('Map compiler limits exceeded: ' + JSON.stringify({ worldFaces, vertices, portals }));
    console.log('MAP LIMITS ' + JSON.stringify({ worldFaces, vertices, portals }));
  }
  if (exe === 'sdHLVIS_x64.exe') {
    // VIS 跑完就能测窗户和门。看不到隔壁教室就先停，别白等一轮烘光。
    for (const script of ['verify-window-visibility.py', 'verify-door-collision.py']) {
      const check = cp.spawnSync(python, ['-B', path.join(__dirname, script), '--map-dir', mapDir], {
        cwd: workspace,
        encoding: 'utf8',
        windowsHide: true,
        maxBuffer: 16 * 1024 * 1024,
      });
      const output = (check.stdout || '') + (check.stderr || '');
      fs.writeFileSync(path.join(logs, script + '.pre-light.log'), output);
      if (check.error || check.status !== 0) {
        console.error(output.slice(-5000));
        process.exit(1);
      }
      console.log('GEOMETRY PASS ' + script);
    }
  }
}

const colliders = path.join(mapDir, 'furniture-colliders.json');
if (fs.existsSync(colliders)) {
  for (const script of ['furniture_hulls.py', 'verify-furniture.py']) {
    cp.execFileSync(python, ['-B', path.join(__dirname, script), mapDir], {
      cwd: workspace,
      stdio: 'inherit',
      windowsHide: true,
    });
  }
}

console.log('MAP COMPILE COMPLETE');
