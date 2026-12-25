const fs = require('fs');
const path = require('path');
const cp = require('child_process');
const root = path.resolve(__dirname, '../..');
const original = path.join(root, 'runtime/cstrike/cl_dlls/client.dll');
const objdump = process.env.BALDI_OBJDUMP || 'objdump';
// 跟着 objdump 里的顺序走，导出序号从 1 开始。动了名字也不能挪位。
const text = cp.execFileSync(objdump, ['-p', original], { encoding: 'utf8', maxBuffer: 4 * 1024 * 1024 });
const tail = text.split('[Ordinal/Name Pointer] Table')[1];
if (!tail) throw new Error('client export table not found');
const exportedNames = [];
for (const line of tail.split(/\r?\n/).slice(1)) {
  const match = /^\s*\[\s*(\d+)\]\s+(\S+)/.exec(line);
  if (!match) {
    if (exportedNames.length) break;
    continue;
  }
  exportedNames.push({ ordinal: Number(match[1]) + 1, name: match[2] });
}

if (exportedNames.length !== 60)
  throw new Error('Expected 60 original client exports, got ' + exportedNames.length);
const hooks = new Set([
  'F', 'Initialize', 'HUD_Init', 'HUD_VidInit', 'HUD_Redraw', 'HUD_Key_Event', 'HUD_Reset',
  'HUD_Shutdown', 'IN_MouseEvent', 'CL_CreateMove', 'V_CalcRefdef', 'IN_ClientLookEvent',
]);
const def = ['LIBRARY client', 'EXPORTS'];
// 本地只接管 hooks 里这几项。其余原样交给 client_cs16，带问号的 C++ 名字要加引号。
for (const { name, ordinal } of exportedNames) {
  const exportName = name.startsWith('?') ? '"' + name + '"' : name;
  const target = hooks.has(name) ? '' : '=client_cs16.' + name;
  def.push('  ' + exportName + target + ' @' + ordinal);
}

fs.writeFileSync(path.join(__dirname, 'client_proxy.def'), def.join('\n') + '\n');
fs.writeFileSync(path.join(__dirname, 'client-exports.json'), JSON.stringify(exportedNames, null, 2) + '\n');
console.log('Generated', exportedNames.length, 'proxy exports with', hooks.size, 'local hooks');
