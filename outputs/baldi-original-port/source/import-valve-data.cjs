// 从本机 Valve 数据目录挑学校要用的资源，保留原目录。有 Steam 快照时逐项核对。
// 原版地图和可执行文件都不打包。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const base = path.resolve(__dirname, '..');
const source = path.resolve(process.argv[2] || path.join(base, '../../work/cs-official-server'));
const destination = path.join(base, 'runtime');
const report = [];
const snapshotFile = path.join(source, 'verified-snapshot.json');
const snapshot = fs.existsSync(snapshotFile) ? JSON.parse(fs.readFileSync(snapshotFile, 'utf8')) : null;
const verifiedFiles = new Map((snapshot?.files || []).map(file => [file.name.replaceAll('\\', '/'), file]));
const allowed = new Set(['models', 'sound', 'sprites', 'events', 'gfx', 'resource']);
const blocked = /\.(exe|dll|com|bat|cmd|ps1|vbs|js|amxx|lnk|asi)$/i;

function copyData(sourceFile, targetFile, game) {
  const relative = path.relative(source, sourceFile).replaceAll('\\', '/'),
    data = fs.readFileSync(sourceFile),
    verified = verifiedFiles.get(relative);
  if (
    snapshot &&
    (!verified ||
      verified.expectedSize !== data.length ||
      verified.expectedSha1 !== crypto.createHash('sha1').update(data).digest('hex'))
  )
    throw Error('Data does not match the verified Steam manifest snapshot: ' + relative);
  fs.mkdirSync(path.dirname(targetFile), { recursive: true });
  if (!fs.existsSync(targetFile) || !fs.readFileSync(targetFile).equals(data))
    fs.writeFileSync(targetFile, data);
  report.push({
    game,
    source: relative,
    destination: path.relative(destination, targetFile).replaceAll('\\', '/'),
    bytes: data.length,
    sha256: crypto.createHash('sha256').update(data).digest('hex'),
    depot: verified?.depot,
    manifestSha1: verified?.expectedSha1,
    origins: verified?.sources || verified?.sourceUrl || verified?.source,
  });
}

function copyTree(from, to, game) {
  for (const item of fs.readdirSync(from, { withFileTypes: true })) {
    if (item.isSymbolicLink()) continue;
    const sourceFile = path.join(from, item.name),
      targetFile = path.join(to, item.name);
    if (item.isDirectory()) copyTree(sourceFile, targetFile, game);
    else if (item.isFile() && !blocked.test(item.name)) {
      copyData(sourceFile, targetFile, game);
    }
  }
}

for (const required of [
  'cstrike/models/v_ak47.mdl',
  'cstrike/models/v_usp.mdl',
  'cstrike/models/v_awp.mdl',
  'valve/gfx.wad',
]) {
  if (!fs.existsSync(path.join(source, required))) throw Error('Official data is incomplete: ' + required);
}

for (const game of ['valve', 'cstrike']) {
  const from = path.join(source, game),
    to = path.join(destination, game);
  for (const item of fs.readdirSync(from, { withFileTypes: true })) {
    const sourceFile = path.join(from, item.name),
      targetFile = path.join(to, item.name);
    if (item.isDirectory() && allowed.has(item.name)) copyTree(sourceFile, targetFile, game);
    else if (
      item.isFile() &&
      /^(?:gfx\.wad|fonts\.wad|decals\.wad|delta\.lst|titles\.txt|commandmenu\.txt|spectatormenu\.txt|spectcammenu\.txt|BotChatter\.db|BotProfile\.db|autobuy\.txt|rebuy\.txt)$/i.test(
        item.name
      )
    ) {
      copyData(sourceFile, targetFile, game);
    }
  }
}

// 两份 delta.lst 都要同步。只改 runtime，下次构建又会把网络字段顺序盖回去。
const officialDelta = ['cstrike', 'valve']
  .map(game => path.join(source, game, 'delta.lst'))
  .find(file => fs.existsSync(file));
if (!officialDelta) throw Error('Missing official delta.lst');
const delta = fs.readFileSync(officialDelta);
for (const file of [path.join(base, 'mod/cstrike/delta.lst'), path.join(destination, 'cstrike/delta.lst')])
  if (!fs.existsSync(file) || !fs.readFileSync(file).equals(delta)) fs.writeFileSync(file, delta);
const result = {
  source:
    'Selected Valve SteamCMD app 90 staging data plus mirror assets matching cached official Steam depot size/SHA-1',
  sourceDirectory: source,
  verification: snapshot
    ? {
        method: snapshot.guarantee,
        manifests: snapshot.manifests,
        selectedCount: snapshot.selectedCount,
        verifiedCount: snapshot.verifiedCount,
      }
    : null,
  scope:
    'User-local compatibility install; standard maps, server executables, and unrelated game modes omitted.',
  files: report,
  bytes: report.reduce((s, r) => s + r.bytes, 0),
};
fs.writeFileSync(path.join(base, 'valve-data-provenance.json'), JSON.stringify(result, null, 2));
console.log(JSON.stringify({ files: report.length, MiB: (result.bytes / 1048576).toFixed(1) }));
