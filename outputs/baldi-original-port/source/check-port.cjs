// 不开游戏，先在磁盘上查一轮资源格式、引用和碰撞。能定位到文件的错误尽量一次报全。
const fs = require('node:fs'),
  path = require('node:path');
const root = path.resolve(__dirname, '..'),
  game = path.join(root, 'runtime/cstrike');
const errors = [],
  report = { sprites: [], sounds: [], models: [], map: null };

function check(ok, message) {
  if (!ok) errors.push(message);
}

function walk(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs
    .readdirSync(dir, { withFileTypes: true })
    .flatMap(e => (e.isDirectory() ? walk(path.join(dir, e.name)) : [path.join(dir, e.name)]));
}

function asset(name) {
  for (const g of ['cstrike', 'valve']) {
    const p = path.join(root, 'runtime', g, name);
    if (fs.existsSync(p)) return p;
  }
  return null;
}

// 在常规语言设置下，ReGameDLL 进图就会预载这批模型和特效。
for (const name of [
  'models/hgibs.mdl', 'models/agibs.mdl', 'models/grenade.mdl', 'models/w_weaponbox.mdl',
  'sprites/zerogxplode.spr', 'sprites/WXplo1.spr', 'sprites/steam1.spr', 'sprites/bubble.spr',
  'sprites/bloodspray.spr', 'sprites/blood.spr', 'sprites/smokepuff.spr', 'sprites/eexplo.spr',
  'sprites/fexplo.spr', 'sprites/fexplo1.spr', 'sprites/radio.spr', 'sprites/b-tele1.spr',
  'sprites/c-tele1.spr', 'sprites/ledglow.spr', 'sprites/laserbeam.spr', 'sprites/laserdot.spr',
  'sprites/explode1.spr',
])
  check(!!asset(name), 'Missing native startup dependency ' + name);
for (const name of [
  'sound/items/9mmclip1.wav', 'sound/weapons/reload3.wav', 'sound/buttons/bell1.wav',
  'sound/buttons/blip1.wav', 'sound/buttons/button11.wav', 'sound/buttons/lightswitch2.wav',
])
  check(!!asset(name), 'Missing native startup sound ' + name);
for (const actor of ['baldi', 'principal', 'playtime', 'sweep', 'prize_angles', 'bully', 'crafters']) {
  const rel = 'sprites/baldi_original/',
    name = actor + '.spr';
  const stand = asset(rel + name),
    down = asset(rel + 'down/' + name);
  if (!stand || !down) {
    check(false, 'Missing actor or down pose ' + actor);
    continue;
  }
  const pose = fs.readFileSync(down),
    original = fs.readFileSync(stand);
  check(
    pose.readInt32LE(8) === 3 &&
      pose.readInt32LE(28) === 1 &&
      pose.readInt32LE(32) === 1 &&
      original.subarray(40, pose.length).equals(pose.subarray(40)),
    'Invalid floor pose or changed pixels ' + actor
  );
}

// GoldSrc SPR v2 的调色板从偏移 42 开始，每种颜色占三个字节。

function firstFrameOffset(sprite) {
  const colors = sprite.readUInt16LE(40);
  return 42 + 3 * colors;
}

function inspectSprite(file) {
  const sprite = fs.readFileSync(file);
  check(sprite.toString('ascii', 0, 4) === 'IDSP' && sprite.readInt32LE(4) === 2, 'Invalid sprite ' + file);
  const frames = sprite.readInt32LE(28);
  let offset = firstFrameOffset(sprite);
  for (let frame = 0; frame < frames; frame++) {
    check(sprite.readInt32LE(offset) === 0, 'Unexpected grouped frame ' + file);
    const width = sprite.readInt32LE(offset + 12);
    const height = sprite.readInt32LE(offset + 16);
    check(width > 0 && height > 0, 'Empty sprite frame ' + file);
    // Xash 限制每帧的宽和高都不能超过 1024。袜子上回就是贴图太高，进游戏变成了紫黑格。
    check(width <= 1024 && height <= 1024, 'Oversized SPR ' + width + 'x' + height + ' ' + file);
    offset += 20 + width * height;
  }
  check(offset === sprite.length, 'Sprite length mismatch ' + file);
  report.sprites.push({ name: path.basename(file), frames, bytes: sprite.length });
}

for (const file of walk(path.join(game, 'sprites/baldi_original')).filter(file => file.endsWith('.spr'))) {
  try {
    inspectSprite(file);
  } catch (error) {
    errors.push(error.message);
  }
}

function inspectSound(file) {
  const wav = fs.readFileSync(file);
  check(
    wav.toString('ascii', 0, 4) === 'RIFF' && wav.toString('ascii', 8, 12) === 'WAVE',
    'Invalid WAV ' + file
  );
  let format, dataBytes;
  for (let offset = 12; offset + 8 <= wav.length;) {
    const size = wav.readUInt32LE(offset + 4);
    const id = wav.toString('ascii', offset, offset + 4);
    if (id === 'fmt ')
      format = {
        format: wav.readUInt16LE(offset + 8),
        channels: wav.readUInt16LE(offset + 10),
        rate: wav.readUInt32LE(offset + 12),
        bits: wav.readUInt16LE(offset + 22),
      };
    if (id === 'data') dataBytes = size;
    // RIFF 的块按双字节对齐，奇数长度后面还有一个填充字节。
    offset += 8 + size + (size % 2);
  }
  check(
    format?.format === 1 &&
      format?.channels === 1 &&
      format?.rate === 22050 &&
      format?.bits === 16 &&
      dataBytes > 0,
    'Unsupported GoldSrc WAV ' + file
  );
  report.sounds.push({ name: path.basename(file), ...format, bytes: dataBytes });
}

for (const file of walk(path.join(game, 'sound/baldi_original')).filter(file => file.endsWith('.wav')))
  inspectSound(file);

const kitModels = [
  'ak47', 'awp', 'usp', 'm4a1', 'mp5', 'p90', 'm3', 'aug', 'deagle', 'flashbang', 'smokegrenade',
  'glock18', 'p228', 'fiveseven', 'xm1014', 'tmp', 'ump45', 'famas', 'scout', 'sg550', 'm249',
  'galil', 'mac10', 'elite', 'sg552', 'g3sg1', 'hegrenade',
];
const controls = fs.readFileSync(path.join(game, 'baldi_controls.cfg'), 'utf8');
const labels = fs.readFileSync(path.join(game, 'titles.txt'), 'utf8').replace(/\r/g, '');
const menus = [
  'Buy', 'CT_BuyPistol', 'BuyShotgun', 'CT_BuySubMachineGun', 'CT_BuyRifle', 'BuyMachineGun',
  'CT_BuyItem',
];
for (const key of menus) check(labels.includes('\n' + key + '\n{'), 'Missing native CS menu ' + key);
check(
  /^bind b "cmd buy"\s*$/im.test(controls) &&
    /^_vgui_menus 0\s*$/m.test(controls) &&
    /^hud_fastswitch 0\s*$/m.test(controls),
  'Native purchase or weapon HUD binding missing'
);
for (let slot = 1; slot <= 10; slot++) {
  const binding = 'bind ' + (slot % 10) + ' slot' + slot;
  check(controls.includes(binding + '\n') || controls.includes(binding + '\r\n'), 'Missing slot ' + slot);
}

check(
  !/draw_gear\(|gear_key\(|baldi_gear /.test(
    fs.readFileSync(path.join(__dirname, 'ui/baldi_client_proxy.c'), 'utf8')
  ),
  'Legacy overlay intercepted CS menus'
);
report.nativeShop = { menus, bind: 'cmd buy', fastSwitch: 0 };
let weaponIcons = 0;
for (const weapon of ['knife', ...kitModels]) {
  const file = asset('sprites/weapon_' + (weapon === 'mp5' ? 'mp5navy' : weapon) + '.txt');
  check(!!file, 'Missing native HUD definition ' + weapon);
  if (!file) continue;
  const hud = fs
    .readFileSync(file, 'utf8')
    .split(/\r?\n/)
    .map(l => l.trim().split(/\s+/));
  for (const label of ['weapon', 'weapon_s']) {
    const row = hud.find(fields => fields[0] === label && fields[1] === '640');
    const sprite = row && asset('sprites/' + row[2] + '.spr');
    check(!!sprite, 'Missing CS selection icon ' + weapon + ' ' + label);
    if (sprite) weaponIcons++;
  }
}

report.nativeShop.weaponIcons = weaponIcons;
for (const name of ['p_knife', ...kitModels.flatMap(key => ['v_', 'p_', 'w_'].map(prefix => prefix + key))]) {
  const file = asset('models/' + name + '.mdl');
  check(!!file, 'Missing native CS model ' + name);
  if (!file) continue;
  const modelBytes = fs.readFileSync(file);
  check(
    modelBytes.toString('ascii', 0, 4) === 'IDST' &&
      modelBytes.readInt32LE(4) === 10 &&
      modelBytes.readInt32LE(72) === modelBytes.length,
    'Invalid native CS model ' + name
  );
  report.models.push({ name, bytes: modelBytes.length, sequences: modelBytes.readInt32LE(164) });
}

// GoldSrc 的 IDST v10 模型有时把纹理拆在 modelT.mdl，动作拆在 model01.mdl、
// model02.mdl 等文件里。仓库里每把枪都得查，别等切过去才发现缺件。
const modelFiles = ['valve', 'cstrike'].flatMap(gameDir =>
  walk(path.join(root, 'runtime', gameDir, 'models')).filter(f => /\.mdl$/i.test(f))
);

function modelLocation(file) {
  const runtime = path.join(root, 'runtime');
  const gameDir = path.relative(runtime, file).split(path.sep)[0];
  const name = path.relative(path.join(runtime, gameDir), file).replaceAll(path.sep, '/');
  return { gameDir, name };
}

const modelAssetNames = new Set(modelFiles.map(file => modelLocation(file).name.toLowerCase()));
report.modelDependencies = [];
for (const file of modelFiles) {
  const modelBytes = fs.readFileSync(file);
  // IDSQ 单独存动作组，不套主模型的头部格式。
  if (
    modelBytes.length < 8 ||
    modelBytes.toString('ascii', 0, 4) !== 'IDST' ||
    modelBytes.readInt32LE(4) !== 10
  )
    continue;
  check(modelBytes.length >= 244, 'Truncated studio model header ' + file);
  if (modelBytes.length < 244) continue;
  const { gameDir, name } = modelLocation(file);
  const stem = name.slice(0, -4),
    textures = modelBytes.readInt32LE(180),
    groups = modelBytes.readInt32LE(172),
    required = [];
  check(textures >= 0, 'Invalid studio texture count ' + name);
  check(groups >= 0 && groups <= 256, 'Invalid studio sequence-group count ' + name);
  if (textures === 0) required.push(stem + 'T.mdl');
  if (groups > 1 && groups <= 256)
    for (let group = 1; group < groups; group++)
      required.push(stem + String(group).padStart(2, '0') + '.mdl');
  const missing = required.filter(dependency => !modelAssetNames.has(dependency.toLowerCase()));
  for (const dependency of missing)
    errors.push('Missing external studio dependency ' + dependency + ' required by ' + gameDir + '/' + name);
  report.modelDependencies.push({ game: gameDir, name, textures, sequenceGroups: groups, required, missing });
}

// 引擎日志和 ReGameDLL 的预载列表都能对上。就算学校里没摆这些实体，开局也会用到。
for (const name of [
  'models/rpgrocket.mdl', 'sprites/voiceicon.spr', 'models/w_antidote.mdl', 'models/w_longjump.mdl',
  'models/w_9mmclip.mdl', 'sprites/smoke.spr',
])
  check(!!asset(name), 'Missing startup precache asset ' + name);

function readScene(name) {
  const b = fs.readFileSync(path.join(game, 'maps', name + '.bsp'));
  if (b.readInt32LE(0) !== 30) throw Error(name + ': expected GoldSrc BSP v30');
  // BSP v30 的目录有 15 项，下面用到实体、平面、纹理、碰撞树和模型。
  const lumps = Array.from({ length: 15 }, (_, i) => ({
    offset: b.readInt32LE(4 + i * 8),
    length: b.readInt32LE(8 + i * 8),
  }));
  for (const [i, l] of lumps.entries())
    if (l.offset < 0 || l.length < 0 || l.offset + l.length > b.length)
      throw Error(name + ': BSP lump outside file: ' + i);
  const ents = b.toString('utf8', lumps[0].offset, lumps[0].offset + lumps[0].length);
  const entities = Array.from(ents.matchAll(/\{([^{}]*)\}/g), m =>
    Object.fromEntries(Array.from(m[1].matchAll(/"([^"]+)"\s+"([^"]*)"/g), p => [p[1], p[2]]))
  );
  check(
    entities.some(e => e.classname === 'info_player_start'),
    name + ': missing player spawn'
  );
  for (const m of ents.matchAll(/"model"\s+"([^"*]+)"/g))
    check(!!asset(m[1]), 'Missing entity asset ' + m[1]);
  // runtime 不带可编辑的 WAD。每张贴图的 mip 数据都得在这张 BSP 里。
  const tex = b.subarray(lumps[2].offset, lumps[2].offset + lumps[2].length),
    count = tex.readInt32LE(0);
  if (count <= 0 || 4 + 4 * count > tex.length) throw Error(name + ': invalid texture directory');
  for (let i = 0; i < count; i++) {
    const off = tex.readInt32LE(4 + 4 * i);
    if (
      off < 4 + 4 * count ||
      off + 40 > tex.length ||
      tex.readInt32LE(off + 24) < 40 ||
      off + tex.readInt32LE(off + 24) >= tex.length
    )
      throw Error(name + ': missing embedded texture ' + i);
  }
  function brush(target, kind) {
    const matches = entities.filter(e => e.targetname === target);
    if (matches.length !== 1 || matches[0].classname !== kind || !/^\*\d+$/.test(matches[0].model))
      throw Error(name + ': missing or ambiguous ' + kind + ' ' + target);
    const model = Number(matches[0].model.slice(1));
    if (model <= 0 || (model + 1) * 64 > lumps[14].length) throw Error(name + ': invalid model ' + target);
    const base = lumps[14].offset + 64 * model;
    const lo = [0, 1, 2].map(k => b.readFloatLE(base + 4 * k)),
      hi = [0, 1, 2].map(k => b.readFloatLE(base + 12 + 4 * k));
    return { target, model, size: hi.map((v, k) => v - lo[k]), center: hi.map((v, k) => (v + lo[k]) / 2) };
  }
  return { b, lumps, ents, entities, brush, textures: count };
}

function checkExterior(brush, exits) {
  return [2183, 5156, 1115, 1180].map((id, i) => {
    const closed = brush('original_masked_' + id, 'func_wall');
    const open = brush('original_door_' + (i % 2 === 0 ? 7395 : 6065) + '_open', 'func_illusionary');
    const goal = exits
      .find(p => Number(p[1]) === i)
      ?.slice(2, 4)
      .map(Number);
    check(goal?.length === 2 && goal.every((x, k) => x === closed.center[k]), 'Misplaced outer door ' + id);
    check(
      closed.size.every((x, k) => x > 0 && x === open.size[k]),
      'Incompatible exterior artwork ' + id
    );
    return { exit: i, goal, closed: closed.target, open: open.target, size: closed.size };
  });
}

function connectedGroups(nodeCount, edges) {
  const neighbors = Array.from({ length: nodeCount }, () => []);
  for (const [, from, to] of edges) {
    const start = +from,
      end = +to;
    if (!neighbors[start] || !neighbors[end]) {
      errors.push('Edge references absent node');
      continue;
    }
    neighbors[start].push(end);
    neighbors[end].push(start);
  }
  const seen = new Set(),
    sizes = [];
  for (let start = 0; start < neighbors.length; start++) {
    if (seen.has(start)) continue;
    const queue = [start];
    seen.add(start);
    for (let index = 0; index < queue.length; index++) {
      for (const next of neighbors[queue[index]]) {
        if (seen.has(next)) continue;
        seen.add(next);
        queue.push(next);
      }
    }
    sizes.push(queue.length);
  }
  return sizes;
}

try {
  const { b, lumps, ents, entities, brush } = readScene('baldi_original');
  const nav = fs
    .readFileSync(path.join(game, 'maps/baldi_original.bnav'), 'utf8')
    .split(/\r?\n/)
    .filter(l => l && !l.startsWith('#'))
    .map(l => l.trim().split(/\s+/));
  const nodes = nav.filter(p => p[0] === 'node'),
    edges = nav.filter(p => p[0] === 'edge'),
    spawn = nav.find(p => p[0] === 'spawn');
  const exits = nav.filter(row => row[0] === 'exit');
  check(nav.filter(p => p[0] === 'book').length === 7, 'Expected seven original books');
  check(exits.length === 4, 'Expected four original exits');
  check(nav.find(p => p[0] === 'baldi')?.length === 4, 'Invalid Baldi navigation config');
  check(nodes.length > 0 && nodes.length <= 1024, 'Invalid navigation node count');
  const components = connectedGroups(nodes.length, edges);
  const clipCount = lumps[9].length / 8,
    modelCount = lumps[14].length / 64;
  report.exteriorDoors = checkExterior(brush, exits);
  const staticModels = entities
    .filter(
      e =>
        e.classname === 'func_wall' &&
        /^(original_static_detail_|original_window_|original_masked_)/.test(e.targetname || '')
    )
    .map(e => {
      const model = Number(e.model.slice(1));
      check(
        Number.isInteger(model) && model > 0 && model < modelCount,
        'Invalid static collision model ' + e.targetname
      );
      const offset = lumps[14].offset + 64 * model,
        origin = (e.origin || '0 0 0').split(/\s+/).map(Number),
        angles = (e.angles || '0 0 0').split(/\s+/).map(Number);
      check(
        angles.every(a => a === 0),
        'Unsupported rotated static collision model ' + e.targetname
      );
      // 先把模型的包围盒扩大到能容下站着的玩家，再用碰撞树细查。
      const extent = [17, 17, 37];
      return {
        name: e.targetname,
        model,
        head: b.readInt32LE(offset + 40),
        origin,
        lo: extent.map((v, k) => b.readFloatLE(offset + 4 * k) + origin[k] - v),
        hi: extent.map((v, k) => b.readFloatLE(offset + 12 + 4 * k) + origin[k] + v),
      };
    });
  // 先查走过的几格，别为一条走廊把全校的柜子都翻一遍。
  const collisionCell = 256,
    collisionGrid = new Map();
  function eachCell(lo, hi, visit) {
    for (let x = Math.floor(lo[0] / collisionCell); x <= Math.floor(hi[0] / collisionCell); x++) {
      for (let y = Math.floor(lo[1] / collisionCell); y <= Math.floor(hi[1] / collisionCell); y++)
        visit(x + ',' + y);
    }
  }
  for (const [index, model] of staticModels.entries()) {
    eachCell(model.lo, model.hi, key => {
      if (!collisionGrid.has(key)) collisionGrid.set(key, new Set());
      collisionGrid.get(key).add(index);
    });
  }
  function candidates(lo, hi) {
    const found = new Set();
    eachCell(lo, hi, key => {
      for (const index of collisionGrid.get(key) || []) found.add(index);
    });
    return Array.from(found, index => staticModels[index]).filter(model =>
      lo.every((v, axis) => v <= model.hi[axis] && hi[axis] >= model.lo[axis])
    );
  }
  const worldHead = b.readInt32LE(lumps[14].offset + 40);
  // 这里的 16 位值还要装大编号的节点，只有末尾的 15 个值代表负数内容码。
  function clipChild(offset) {
    const raw = b.readUInt16LE(offset);
    return raw >= 65521 ? raw - 65536 : raw;
  }
  function clipPlane(index) {
    if (index < 0 || index >= clipCount) throw Error('Invalid BSP clipnode ' + index);
    const offset = lumps[9].offset + index * 8;
    const planeIndex = b.readInt32LE(offset);
    const planeOffset = lumps[1].offset + planeIndex * 20;
    return {
      normal: [0, 1, 2].map(axis => b.readFloatLE(planeOffset + axis * 4)),
      distance: b.readFloatLE(planeOffset + 12),
      children: [clipChild(offset + 4), clipChild(offset + 6)],
    };
  }

  function signedDistance(point, plane) {
    return point.reduce((sum, coord, axis) => sum + coord * plane.normal[axis], -plane.distance);
  }

  function hullContents(point, clip = worldHead) {
    let steps = 0;
    while (clip >= 0) {
      if (++steps > clipCount) throw Error('Cyclic BSP collision tree');
      const plane = clipPlane(clip);
      clip = plane.children[signedDistance(point, plane) < 0 ? 1 : 0];
    }
    return clip;
  }

  // 一条边的两端都能站人，中间也可能正好有堵墙。
  // 遇到切面就在交点拆成两段，两边都能过才算通。
  function hullSegment(start, end, clip = worldHead, depth = 0) {
    if (clip < 0) return clip !== -2;
    if (depth > clipCount) throw Error('Cyclic BSP collision tree');
    const plane = clipPlane(clip);
    const from = signedDistance(start, plane),
      to = signedDistance(end, plane);
    if (from >= 0 && to >= 0) return hullSegment(start, end, plane.children[0], depth + 1);
    if (from < 0 && to < 0) return hullSegment(start, end, plane.children[1], depth + 1);
    const fraction = from / (from - to);
    const middle = start.map((coord, axis) => coord + fraction * (end[axis] - coord));
    return (
      hullSegment(start, middle, plane.children[from >= 0 ? 0 : 1], depth + 1) &&
      hullSegment(middle, end, plane.children[to >= 0 ? 0 : 1], depth + 1)
    );
  }
  function local(point, model) {
    return point.map((v, k) => v - model.origin[k]);
  }
  function collisionContents(point) {
    const result = hullContents(point);
    if (result === -2) return result;
    return candidates(point, point).some(m => hullContents(local(point, m), m.head) === -2) ? -2 : result;
  }
  function collisionSegment(start, end) {
    if (!hullSegment(start, end)) return false;
    const lo = start.map((v, axis) => Math.min(v, end[axis])),
      hi = start.map((v, axis) => Math.max(v, end[axis]));
    return candidates(lo, hi).every(model => hullSegment(local(start, model), local(end, model), model.head));
  }
  const point = spawn.slice(1, 4).map(Number),
    content = collisionContents(point);
  check(content !== -2, 'Player spawn is inside world/static BSP solid');
  const navPoints = nodes.map(p => p.slice(2, 5).map(Number));
  const blockedNodes = navPoints.filter(p => collisionContents(p) === -2).length;
  const blockedEdges = edges.filter(p => !collisionSegment(navPoints[+p[1]], navPoints[+p[2]])).length;
  check(blockedNodes === 0, 'Navigation nodes intersect world/static BSP collision');
  check(blockedEdges === 0, 'Navigation edges intersect world/static BSP collision');
  check(components.length === 1, 'Disconnected navigation graph');
  const skyName = ents.match(/"skyname"\s+"([^"]+)"/)?.[1];
  check(skyName === 'baldi_original', 'Missing original sky environment');
  report.sky = [];
  for (const side of ['rt', 'bk', 'lf', 'ft', 'up', 'dn']) {
    const name = 'gfx/env/' + skyName + side + '.tga',
      file = asset(name);
    check(!!file, 'Missing sky face ' + name);
    if (!file) continue;
    const data = fs.readFileSync(file),
      w = data.readUInt16LE(12),
      h = data.readUInt16LE(14),
      bits = data[16];
    check(
      data[2] === 2 &&
        w > 0 &&
        w === h &&
        (bits === 24 || bits === 32) &&
        data.length >= 18 + w * h * (bits / 8),
      'Invalid original sky TGA ' + name
    );
    report.sky.push({ name, width: w, height: h, bits });
  }
  report.map = {
    bytes: b.length,
    entities: (ents.match(/"classname"/g) || []).length,
    nodes: nodes.length,
    edges: edges.length,
    components: components.sort((a, b) => b - a),
    blockedNodes,
    blockedEdges,
    staticCollisionModels: staticModels.length,
    collisionBroadphaseCell: collisionCell,
    spawn: point,
    spawnContents: content,
  };
} catch (e) {
  errors.push('Map: ' + e.message);
}

// 彩蛋房也要拿地图实体和插件里的坐标对一遍，尤其是门和出生点。
report.bonusMaps = [];
for (const [name, prefix] of [
  ['baldi_secret', 'g_secret'],
  ['baldi_testroom', 'g_test'],
]) {
  try {
    const { b, entities, brush, textures } = readScene(name);
    const scene = fs.readFileSync(path.join(__dirname, 'baldi_bonus_scene.inc'), 'utf8');
    function points(key) {
      const line = scene.split(/\r?\n/).find(l => l.includes('Float:' + prefix + key + '['));
      if (!line) throw Error('missing scene positions ' + key);
      return Array.from(line.matchAll(/\{\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+)\s*\}/g), m =>
        m.slice(1).map(Number)
      );
    }
    const aligned = (a, b) =>
      a?.length === 3 && b?.length === 3 && a.every((v, k) => Math.abs(v - b[k]) < 0.01);
    const spawn = entities
      .find(e => e.classname === 'info_player_start')
      ?.origin?.split(/\s+/)
      .map(Number);
    check(aligned(spawn, points('Spawn')[0]), name + ': mismatched spawn');
    check(
      entities.some(e => e.classname === 'worldspawn' && e.skyname === 'baldi_original'),
      name + ': missing original sky'
    );
    if (name === 'baldi_secret') {
      const closed = brush('bonus_secret_door', 'func_wall'),
        open = brush('bonus_secret_door_open', 'func_illusionary');
      check(
        aligned(closed.center, points('Door')[0]) &&
          aligned(closed.center, open.center) &&
          aligned(closed.size, open.size),
        'Secret door mismatch'
      );
      for (const key of ['Filename', 'Banana', 'Baldi']) {
        const id = key.toLowerCase(),
          sprite = entities.find(e => e.targetname === 'bonus_' + id);
        check(
          sprite?.classname === 'env_sprite' &&
            sprite.model === 'sprites/baldi_original/bonus/' + id + '.spr',
          'Missing Secret sprite ' + id
        );
        if (key !== 'Baldi')
          check(
            aligned(sprite?.origin?.split(/\s+/).map(Number), points(key)[0]),
            'Misplaced Secret sprite ' + id
          );
      }
    } else {
      const faces = points('Faces');
      check(
        faces.length === 2 && !aligned(faces[0], faces[1]),
        'TestRoom needs two separate actor positions'
      );
      check(!!asset('sprites/baldi_original/bonus/placeface.spr'), 'Missing TestRoom actor sprite');
    }
    report.bonusMaps.push({ name, bytes: b.length, entities: entities.length, spawn, textures });
  } catch (e) {
    errors.push(name + ': ' + e.message);
  }
}

// 有些资源在交互时才从 Pawn 里点名，用地图里的实体清单找不全。
for (const name of [
  'baldi', 'tutor_wave', 'tutor_talk', 'principal', 'playtime', 'playtime_none', 'sweep',
  'prize_angles', 'bully', 'crafters',
  ...Array.from({ length: 10 }, (_, i) => 'items/item' + (i + 1)),
  'items/bsoda_spray', 'items/alarm_drop', 'items/phone', 'items/tape_open', 'items/tape_closed',
])
  check(!!asset('sprites/baldi_original/' + name + '.spr'), 'Missing original interaction sprite ' + name);
for (const file of fs
  .readdirSync(__dirname)
  .filter(f => f === 'baldi_original.sma' || /^baldi_.*\.inc$/.test(f))) {
  const source = fs.readFileSync(path.join(__dirname, file), 'utf8');
  for (const match of source.matchAll(/"(baldi_original\/[^"%]*\.wav)"/g))
    check(!!asset('sound/' + match[1]), 'Missing source-referenced audio ' + match[1]);
}

check(report.sprites.length >= 14, 'Missing original character/book sprites');
check(
  fs.existsSync(path.join(game, 'addons/amxmodx/plugins/baldi_original.amxx')),
  'Missing compiled adapter'
);
report.client = [];
for (const name of [
  'menu.dll', 'cl_dlls/menu.dll', 'cl_dlls/client.dll', 'cl_dlls/client_cs16.dll',
  'cl_dlls/menu_cs16.dll',
]) {
  try {
    const b = fs.readFileSync(path.join(game, name)),
      pe = b.readUInt32LE(60);
    check(
      b.toString('ascii', 0, 2) === 'MZ' &&
        b.toString('ascii', pe, pe + 4) === 'PE\0\0' &&
        b.readUInt16LE(pe + 4) === 0x14c &&
        b.readUInt16LE(pe + 24) === 0x10b,
      'Expected x86 Windows DLL ' + name
    );
    report.client.push({ name, bytes: b.length });
  } catch (e) {
    errors.push('Client dependency ' + name + ': ' + e.message);
  }
}

try {
  check(
    fs.readFileSync(path.join(game, 'menu.dll')).equals(fs.readFileSync(path.join(game, 'cl_dlls/menu.dll'))),
    'Menu fallback and dllpath versions differ'
  );
} catch (e) {
  errors.push('Menu path validation: ' + e.message);
}

for (const name of ['title', 'start', 'story', 'endless', 'font_comic']) {
  const f = path.join(game, 'gfx/baldi_original/ui/' + name + '.png');
  try {
    check(
      fs
        .readFileSync(f)
        .subarray(0, 8)
        .equals(Buffer.from([137, 80, 78, 71, 13, 10, 26, 10])),
      'Invalid original menu PNG ' + name
    );
  } catch (e) {
    errors.push('Missing original menu PNG ' + name);
  }
}

try {
  const crypto = require('crypto');
  const source = JSON.parse(fs.readFileSync(path.join(__dirname, 'ui/assets/manifest.json'), 'utf8'));
  const frames = source.textures.filter(t => /^spin\d{4}$/.test(t.name));
  const spin = report.sprites.find(t => t.name === 'load_spin.spr');
  check(frames.length === 48 && spin?.frames === 48, 'Incomplete LOAD sequence');
  const sha = f => crypto.createHash('sha256').update(fs.readFileSync(f)).digest('hex');
  for (const im of [...frames, source.textures.find(t => t.name === 'warning')]) {
    check(
      sha(path.join(game, 'gfx/baldi_original/ui/' + im.name + '.png')) === im.sha256 &&
        sha(path.join(root, 'extracted', im.source)) === im.sha256,
      'Original LOAD asset mismatch ' + im.name
    );
  }
  const panels = ['gfx/shell/loading.bmp'];
  for (const map of ['baldi_original', 'baldi_secret', 'baldi_testroom'])
    for (const shape of ['4x3', '16x9']) panels.push('levelshots/' + map + '_' + shape + '.bmp');
  for (const name of panels) {
    const file = path.join(game, name);
    const buf = fs.readFileSync(file);
    // 游戏自己截的图也能过宽高检查，直接对照构建时的底图。
    check(buf.equals(fs.readFileSync(path.join(root, 'mod/cstrike', name))), 'Replaced LOAD bitmap ' + name);
    if (name.startsWith('levelshots/')) {
      const bsp = path.join(game, 'maps', path.basename(name).replace(/_(4x3|16x9)\.bmp$/, '.bsp'));
      const seconds = f => Math.floor(fs.statSync(f).mtimeMs / 1000);
      check(seconds(file) >= seconds(bsp), 'LOAD bitmap older than map ' + name);
    }
    check(
      buf.toString('ascii', 0, 2) === 'BM' &&
        buf.readInt32LE(22) === 480 &&
        buf.readInt32LE(18) === (name.includes('16x9') ? 852 : 640) &&
        buf.readUInt32LE(2) === buf.length,
      'Invalid LOAD bitmap ' + name
    );
  }
  const icon = fs.readFileSync(path.join(game, 'gfx/lambda.bmp'));
  check(icon.readUInt16LE(28) === 32 && icon.subarray(54).every(x => x === 0), 'Unexpected fallback icon');
  report.loading = { frames: frames.length, hudFrames: spin?.frames, bitmapPaths: panels };
} catch (e) {
  errors.push('Loading assets: ' + e.message);
}

// 菜单预览、安装包和实际运行目录要用同一张精灵图。

function checkUiCopies(data, base, name, message) {
  check(
    data.equals(fs.readFileSync(path.join(root, 'mod/cstrike', base, name))) &&
      data.equals(fs.readFileSync(path.join(__dirname, 'ui/sprites', name))),
    message + name
  );
}

try {
  const base = 'sprites/baldi_original/ui/';
  const buttons = ['ok', ...Array.from({ length: 10 }, (_, i) => 'key_' + i), 'key_clear', 'key_minus'];
  for (const key of buttons) {
    const name = 'math_' + key + '.spr';
    const data = fs.readFileSync(path.join(game, base, name));
    checkUiCopies(data, base, name, 'Mismatched keypad sprite ');
    const offset = firstFrameOffset(data),
      pixels = data.readInt32LE(offset + 12) * data.readInt32LE(offset + 16);
    const normal = data.subarray(offset + 20, offset + 20 + pixels),
      hover = data.subarray(offset + 40 + pixels);
    check(
      data.readInt32LE(28) === 2 && normal.length === hover.length && !normal.equals(hover),
      'Missing or identical highlighted state ' + name
    );
  }
  report.keypad = { buttons: buttons.length, framesPerButton: 2 };
} catch (e) {
  errors.push('Think Pad assets: ' + e.message);
}

try {
  const base = 'sprites/baldi_original/ui/';
  const entries = JSON.parse(
    fs.readFileSync(path.join(__dirname, 'ui/sprites/manifest.json'), 'utf8')
  ).entries;
  for (const [name, sequence] of [
    ['pause_yes.spr', 'Nod'],
    ['pause_no.spr', 'HeadShake'],
  ]) {
    const data = fs.readFileSync(path.join(game, base, name)),
      entry = entries.find(s => s.sprite === name);
    checkUiCopies(data, base, name, 'Pause asset differs ');
    check(
      entry.sources.length === 48 &&
        entry.sources.every((file, i) =>
          file.endsWith('_' + sequence + String(i).padStart(4, '0') + '.png')
        ) &&
        entry.animation.effective_frame_rate === 60 &&
        entry.animation.loop &&
        entry.animation.idle_frame === 0,
      'Pause clip order or timing ' + name
    );
    const stride = 20 + 128 * 128,
      start = firstFrameOffset(data);
    check(
      data.toString('ascii', 0, 4) === 'IDSP' &&
        data.readInt32LE(4) === 2 &&
        data.readInt32LE(28) === 48 &&
        data.length === start + 48 * stride,
      'Pause sprite header or length ' + name
    );
    const frames = new Set();
    for (let i = 0; i < 48; i++) {
      const h = start + i * stride,
        px = data.subarray(h + 20, h + stride);
      check(
        data.readInt32LE(h) === 0 &&
          data.readInt32LE(h + 12) === 128 &&
          data.readInt32LE(h + 16) === 128 &&
          px.includes(255) &&
          px.some(x => x !== 255),
        'Pause frame ' + name + ' ' + i
      );
      frames.add(px.toString('base64'));
    }
    check(frames.size > 1, 'Static pause sprite ' + name);
  }
  report.pause = { buttons: 2, framesPerButton: 48, fps: 60 };
} catch (e) {
  errors.push('Classic pause: ' + e.message);
}

report.errors = errors;
report.ok = !errors.length;
report.playTest = 'NOT_RUN_BY_AUTOMATION';
fs.mkdirSync(path.join(root, 'logs'), { recursive: true });
fs.writeFileSync(path.join(root, 'logs/static-check.json'), JSON.stringify(report, null, 2));
console.log(
  JSON.stringify(
    {
      ok: report.ok,
      errors,
      sprites: report.sprites.length,
      sounds: report.sounds.length,
      models: report.models,
      map: report.map,
      exteriorDoors: report.exteriorDoors?.length,
      bonusMaps: report.bonusMaps,
    },
    null,
    2
  )
);
process.exitCode = errors.length ? 1 : 0;
