// 从任意目录用 Node 运行。先编译菜单和 HUD，跑过 ABI 和界面测试才装进游戏目录。
// 测试用的是模拟引擎，不会把游戏窗口弹出来。
'use strict';
const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const crypto = require('crypto');
const ui = __dirname;
const port = path.resolve(ui, '..', '..');
const mod = path.join(port, 'mod', 'cstrike');
const runtime = path.join(port, 'runtime', 'cstrike');
const smoke = path.join(ui, 'smoke');
const buildTemp = path.join(ui, 'build-temp');
fs.mkdirSync(buildTemp, { recursive: true });
const buildEnv = { ...process.env, TEMP: buildTemp, TMP: buildTemp, TMPDIR: buildTemp };
const clientOnly = process.argv.includes('--client-only');
const gcc = process.env.BALDI_GCC || 'gcc';
const python =
  process.env.BALDI_PYTHON ||
  'python';

function run(exe, args, cwd = port) {
  const result = cp.spawnSync(exe, args, {
    cwd,
    env: buildEnv,
    windowsHide: true,
    encoding: 'utf8',
    maxBuffer: 8 * 1024 * 1024,
  });
  if (result.error) throw result.error;
  if (result.status !== 0)
    throw new Error(`${exe} exited ${result.status}\n${result.stdout || ''}${result.stderr || ''}`);
  if (result.stdout && /PASS|original UI|Copied/.test(result.stdout)) process.stdout.write(result.stdout);
}

function copy(src, dest) {
  if (!fs.existsSync(src)) throw new Error(`Missing ${src}`);
  fs.mkdirSync(path.dirname(dest), { recursive: true });
  fs.copyFileSync(src, dest);
}

function same(a, b) {
  if (!fs.existsSync(a) || !fs.existsSync(b)) return false;
  const digest = file => crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
  return digest(a) === digest(b);
}

function assertX86(file) {
  const dll = fs.readFileSync(file);
  const pe = dll.readUInt32LE(0x3c);
  if (
    dll.toString('ascii', 0, 2) !== 'MZ' ||
    dll.toString('ascii', pe, pe + 2) !== 'PE' ||
    dll.readUInt16LE(pe + 4) !== 0x14c
  )
    throw new Error(`Not a 32-bit x86 DLL: ${file}`);
}

function backupNative(name, backup) {
  const dir = path.join(runtime, 'cl_dlls');
  const native = path.join(dir, name);
  const saved = path.join(dir, backup);
  if (!fs.existsSync(saved)) {
    if (!fs.existsSync(native) || fs.statSync(native).size < 500000 || same(native, path.join(ui, name)))
      throw new Error(`Cannot safely identify original ${name}; place it at ${saved}`);
    copy(native, saved);
  }
  assertX86(saved);
  copy(saved, path.join(mod, 'cl_dlls', backup));
  return saved;
}

run(process.execPath, [path.join(ui, 'check-abi.cjs')]);
run(process.execPath, [path.join(ui, 'generate-forwarders.cjs')]);
// 找到原图才重新生成菜单 PNG 和 HUD 精灵。只编客户端时两边都别动。
const titleImage = path.join(port, 'extracted', 'Texture2D', 'sharedassets1.assets', '44_title_final.png');
if (!clientOnly && fs.existsSync(titleImage)) {
  run(process.execPath, [path.join(ui, 'prepare-assets.cjs')]);
  run(python, [path.join(ui, 'prepare-hud-sprites.py')]);
}

const upstream = path.join(ui, 'upstream');
run(gcc, [
  '-m32', '-O2', '-static-libgcc', '-shared', '-o',
  path.join(ui, 'client.dll'),
  path.join(ui, 'baldi_client_proxy.c'),
  path.join(ui, 'client_proxy.def'),
  '-luser32',
]);
if (!clientOnly)
  run(gcc, [
    '-m32', '-O2', '-static-libgcc', '-shared',
    '-I' + upstream,
    '-o',
    path.join(ui, 'menu.dll'),
    path.join(ui, 'baldi_menu.c'),
    '-luser32',
  ]);
assertX86(path.join(ui, 'client.dll'));
assertX86(path.join(ui, 'menu.dll'));

// F 表、原客户端转发、HUD 消息、按键、菜单都测一遍。
// 平铺目录能跑还不够，再照 runtime 的层级摆一遍，专门抓 DLL 路径问题。
run(gcc, [
  '-m32', '-O0', '-static-libgcc', '-shared', '-o',
  path.join(smoke, 'client_cs16.dll'),
  path.join(smoke, 'original_stub.c'),
]);
run(gcc, [
  '-m32', '-O0', '-static-libgcc',
  '-I' + upstream,
  '-o',
  path.join(smoke, 'mock_ui.exe'),
  path.join(smoke, 'mock_ui.c'),
  '-luser32',
]);
copy(path.join(ui, 'client.dll'), path.join(smoke, 'client.dll'));
copy(path.join(ui, 'menu.dll'), path.join(smoke, 'menu.dll'));
run(path.join(smoke, 'mock_ui.exe'), [], smoke);
const layout = path.join(smoke, 'layout');
copy(path.join(ui, 'client.dll'), path.join(layout, 'cstrike', 'cl_dlls', 'client.dll'));
copy(path.join(smoke, 'client_cs16.dll'), path.join(layout, 'cstrike', 'cl_dlls', 'client_cs16.dll'));
copy(path.join(ui, 'menu.dll'), path.join(layout, 'cstrike', 'menu.dll'));
copy(path.join(smoke, 'mock_ui.exe'), path.join(layout, 'mock_ui.exe'));
run(path.join(layout, 'mock_ui.exe'), ['nested'], layout);

// --client-only 只换 HUD 客户端，菜单、贴图和读图画面留在原地。
if (clientOnly) {
  const file = path.join(ui, 'client.dll');
  const shipped = path.join(mod, 'cl_dlls/client.dll');
  const live = path.join(runtime, 'cl_dlls/client.dll');
  if (!same(path.join(ui, 'menu.dll'), path.join(runtime, 'menu.dll')))
    throw new Error('Menu changed. Run the full UI build.');
  copy(file, shipped);
  // 游戏开着时 DLL 可能还在用。先备好新文件，只在 Windows 允许时给旧版改名。
  // 新版装不上就换回旧名，让当前这局继续用它。
  const staged = path.join(runtime, 'cl_dlls/client.dll.next');
  copy(shipped, staged);
  if (!same(file, staged)) throw new Error('Staged client does not match build');
  try {
    fs.renameSync(staged, live);
  } catch (e) {
    if (!['EPERM', 'EACCES', 'EBUSY'].includes(e.code)) throw e;
    const backup = path.join(buildTemp, 'client-' + Date.now() + '.dll.bak');
    fs.renameSync(live, backup);
    try {
      fs.renameSync(staged, live);
    } catch (installError) {
      fs.renameSync(backup, live);
      throw installError;
    }
  }
  if (!same(file, live)) throw new Error('Installed client differs from the tested client');
  console.log('PASS tested HUD client installed to mod and runtime');
  process.exit(0);
}

// 连接初期和换 BSP 时菜单还画不了，Xash 会自己找 BMP 顶一下。
const fallback = path.join(buildTemp, 'load-fallback.exe');
run(gcc, ['-m32', '-O2', '-static-libgcc', '-o', fallback, path.join(ui, 'load-fallback.c')]);
run(
  fallback,
  [path.join(ui, 'sprites/load_spin.spr'), path.join(mod, 'sprites/baldi_original/ui/font_comic.spr')],
  buildTemp
);
backupNative('client.dll', 'client_cs16.dll');
backupNative('menu.dll', 'menu_cs16.dll');
for (const game of [mod, runtime]) {
  copy(path.join(ui, 'client.dll'), path.join(game, 'cl_dlls', 'client.dll'));
  copy(path.join(ui, 'menu.dll'), path.join(game, 'cl_dlls', 'menu.dll'));
  copy(path.join(ui, 'menu.dll'), path.join(game, 'menu.dll'));
  copy(path.join(buildTemp, 'lambda.bmp'), path.join(game, 'gfx/lambda.bmp'));
  copy(path.join(buildTemp, 'load4x3.bmp'), path.join(game, 'gfx/shell/loading.bmp'));
  for (const map of ['baldi_original', 'baldi_secret', 'baldi_testroom'])
    for (const size of ['4x3', '16x9'])
      copy(
        path.join(buildTemp, 'load' + size + '.bmp'),
        path.join(game, 'levelshots', map + '_' + size + '.bmp')
      );
  const gfx = path.join(game, 'gfx', 'baldi_original', 'ui');
  const sprites = path.join(game, 'sprites', 'baldi_original', 'ui');
  for (const [folder, suffix, target] of [
    ['assets', '.png', gfx],
    ['sprites', '.spr', sprites],
  ]) {
    const from = path.join(ui, folder);
    for (const name of fs.readdirSync(from)) {
      if (name.endsWith(suffix)) copy(path.join(from, name), path.join(target, name));
    }
  }
}

const fontSpr = path.join(mod, 'sprites', 'baldi_original', 'ui', 'font_comic.spr');
const fontPng = path.join(mod, 'gfx', 'baldi_original', 'ui', 'font_comic.png');
if (!fs.existsSync(fontSpr) || !fs.existsSync(fontPng))
  throw new Error('Original Comic font assets missing; run generate-ui-font.py first');
copy(fontSpr, path.join(runtime, 'sprites', 'baldi_original', 'ui', 'font_comic.spr'));
copy(fontPng, path.join(runtime, 'gfx', 'baldi_original', 'ui', 'font_comic.png'));
if (!same(path.join(runtime, 'cl_dlls', 'menu.dll'), path.join(runtime, 'menu.dll')))
  throw new Error('Menu install locations differ');
console.log('PASS original Baldi native UI installed to mod and runtime');
