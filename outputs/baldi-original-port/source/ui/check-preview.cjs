'use strict';
const cp = require('child_process'),
  path = require('path');
const temp = path.join(__dirname, 'build-temp');
require('node:fs').mkdirSync(temp, { recursive: true });
const env = { ...process.env, TEMP: temp, TMP: temp, TMPDIR: temp };

function run(exe, args) {
  const result = cp.spawnSync(exe, args, {
    cwd: __dirname,
    env,
    encoding: 'utf8',
    windowsHide: true,
    maxBuffer: 8 * 1024 * 1024,
  });
  if (result.error) throw result.error;
  if (result.status !== 0) throw Error(result.stdout + '\n' + result.stderr);
  if (result.stdout) console.log(result.stdout);
}

// 先让 C 端记下实际绘制命令，再让 Python 拿交付的贴图还原画面。
run(process.env.BALDI_GCC || 'gcc', [
  '-m32', '-O0', '-static-libgcc', '-Iupstream', '-o', 'render-preview.exe', 'render-preview.c',
  '-luser32',
]);
run(path.join(__dirname, 'render-preview.exe'), []);
run(process.env.BALDI_PYTHON || 'python', ['render-preview.py']);
