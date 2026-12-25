const fs = require('node:fs'),
  path = require('node:path'),
  cp = require('node:child_process');
const root = path.resolve(__dirname, '..'),
  runtime = path.join(root, 'runtime');
for (const file of [
  'cstrike/menu.dll', 'cstrike/cl_dlls/menu.dll', 'cstrike/cl_dlls/client.dll',
  'cstrike/cl_dlls/client_cs16.dll', 'cstrike/cl_dlls/menu_cs16.dll', 'cstrike/maps/baldi_secret.bsp',
  'cstrike/maps/baldi_testroom.bsp', 'cstrike/maps/baldi_original.bsp',
  'cstrike/maps/baldi_original.bnav', 'cstrike/models/v_ak47.mdl',
  'cstrike/addons/amxmodx/plugins/baldi_original.amxx',
])
  if (!fs.existsSync(path.join(runtime, file))) throw Error('Build is incomplete: ' + file);

// Xash 要两个名额才走 CS 的多人规则。只听本机，空出来那位不用补机器人。
const args = [
  '-game', 'cstrike', '-windowed', '-width', '960', '-height', '720',
  '-noip6', '-nobots', '-nointro', '-log', 'baldi-original.log', '-logtime',
  '+sv_lan', '1', '+ip', '127.0.0.1', '+maxplayers', '2', '+coop', '0', '+gl_overbright', '0',
];
const selftest = process.argv.includes('--selftest');
if (selftest) args.push('+baldi_start_story');
else if (process.argv.includes('--gameplay')) args.push('+map', 'baldi_original');

// 上次测到一半关了窗口，普通开局也不能接着自动答题。
// 先清掉残留，再按启动参数写本轮的请求。
const testRequest = ['baldi-selftest.request', 'explicit native regression run\n'];
const menuRequest = ['baldi-selftest.menu', 'return to original menu after regression checks\n'];
const bonusRequest = ['baldi-bonus.request', '1 0 0\n'];
for (const [name] of [testRequest, menuRequest, bonusRequest]) {
  const request = path.join(runtime, 'cstrike', name);
  if (fs.existsSync(request)) fs.unlinkSync(request);
}

if (selftest) {
  for (const [name, body] of [bonusRequest, testRequest, menuRequest])
    fs.writeFileSync(path.join(runtime, 'cstrike', name), body);
}

const monitor = process.argv.includes('--monitor');
const logs = path.join(root, 'logs');
const launchFile = path.join(logs, 'launch.json');
const executable = path.join(runtime, 'xash3d.exe');
fs.mkdirSync(logs, { recursive: true });

function archiveLog(filename, label) {
  const file = path.join(runtime, filename);
  if (fs.existsSync(file)) fs.copyFileSync(file, path.join(logs, label + '-before-' + Date.now() + '.log'));
  return file;
}

archiveLog('baldi-original.log', 'engine');
const uiLog = archiveLog('baldi-ui.log', 'ui');
fs.writeFileSync(uiLog, '');

function writeLaunch(info) {
  fs.writeFileSync(launchFile, JSON.stringify(info, null, 2));
}

let launch;
const child = cp.spawn(executable, args, {
  cwd: runtime,
  detached: true,
  stdio: 'ignore',
  windowsHide: false,
});
child.on('error', e => {
  console.error(e.message);
  process.exitCode = 1;
});
child.on('spawn', () => {
  launch = { pid: child.pid, executable, args, started: new Date().toISOString() };
  writeLaunch(launch);
  console.log('Started original-resource compatibility build, PID ' + child.pid);
  if (!monitor) child.unref();
});
child.on('exit', (code, signal) => {
  if (launch) writeLaunch({ ...launch, ended: new Date().toISOString(), exitCode: code, signal });
  console.log(JSON.stringify({ pid: child.pid, exitCode: code, signal }));
  process.exitCode = code ? 1 : 0;
});
