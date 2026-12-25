const fs = require('node:fs');
const path = require('node:path');
const root = path.resolve(__dirname, '../../../..');
// 接口表靠下标取函数。动 HUD 前先对一遍 Xash 的 cdll_int.h，数错一格可就调到隔壁了。
const source = fs.readFileSync(
  path.join(root, 'work/xash-source/xash3d-fwgs-master/engine/cdll_int.h'),
  'utf8'
);
const body = source.split('typedef struct cl_enginefuncs_s')[1].split('} cl_enginefunc_t;')[0];
const statements = body
  .replace(/\/\*[\s\S]*?\*\//g, '')
  .replace(/\/\/[^\r\n]*/g, '')
  .split(';');
const fields = statements
  .map(statement => {
    const functionPtr = statement.match(/\(\s*\*\s*([A-Za-z0-9_]+)\s*\)/);
    const dataPtr = statement.match(/\*\s*([A-Za-z0-9_]+)\s*$/);
    return functionPtr?.[1] || dataPtr?.[1];
  })
  .filter(Boolean);
const wanted = [
  'pfnSPR_Load', 'pfnSPR_Set', 'pfnFillRGBA', 'pfnFillRGBABlend', 'pfnGetScreenInfo',
  'pfnHookUserMsg', 'pfnClientCmd', 'pfnDrawConsoleString', 'pfnDrawSetTextColor', 'Cvar_SetValue',
  'GetMousePosition', 'pfnGetMousePos', 'pfnSetMouseEnable', 'pfnSPR_DrawGeneric', 'pTriAPI',
];
for (const name of wanted) console.log(name, fields.indexOf(name));
console.log('fields', fields.length);
if (fields.length < 120) throw new Error(`Unexpected cl_enginefunc_t size: ${fields.length}`);
