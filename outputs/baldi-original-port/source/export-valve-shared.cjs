#!/usr/bin/env node
'use strict';
// 从本地 SteamCMD 目录分批挑出 Valve 共用资源，逐批记进度。
// 文件读完整以后还要核对缓存清单，大小和 SHA-1 都对上才收。
const fs = require('node:fs');
const fsp = require('node:fs/promises');
const path = require('node:path');
const crypto = require('node:crypto');
const { parseManifest } = require('./verify-staged-valve.cjs');

const workspace = path.resolve(__dirname, '../../..');
const cache = path.join(workspace, 'work/steamcmd/depotcache');
const stagingRoot = path.join(workspace, 'work/cs-official-server/steamapps/downloading/70');
const installedRoot = path.join(workspace, 'work/cs-official-server');
const exportDir = path.join(workspace, 'work/cs-verified-valve');
const snapshotPath = path.join(exportDir, 'verified-snapshot.json');
const reportPath = path.join(
  workspace,
  'outputs/baldi-original-port/logs/staged-valve-shared-verification.json'
);

function safePath(root, name) {
  const file = path.resolve(root, name),
    rel = path.relative(root, file);
  if (rel === '..' || rel.startsWith('..' + path.sep) || path.isAbsolute(rel))
    throw Error('Path escapes root: ' + name);
  return file;
}

function sha1(bytes) {
  return crypto.createHash('sha1').update(bytes).digest('hex');
}

async function manifest(depot, gid) {
  const file = path.join(cache, `${depot}_${gid}.manifest`);
  return { ...parseManifest(await fsp.readFile(file), file), manifestPath: file };
}

function relativeResource(resource) {
  const normalized = String(resource).replaceAll('\\', '/').replace(/^\/+/, '');
  if (/^(?:sound|models|sprites|gfx|events|resource)\//i.test(normalized)) return normalized;
  if (/\.(?:wav|mp3)$/i.test(normalized)) return 'sound/' + normalized;
  return normalized;
}

function extractPrecache(file) {
  const source = fs.readFileSync(file, 'utf8'),
    result = [];
  const precacheCall = /PRECACHE_(MODEL|SOUND|GENERIC)\s*\(\s*"([^"]+)"/g;
  for (const match of source.matchAll(precacheCall))
    result.push(match[1] === 'SOUND' ? 'sound/' + match[2] : match[2]);
  return result;
}

async function selection() {
  const [cs, valve, support] = await Promise.all([
    manifest(11, '3018093494972814332'),
    manifest(1, '2667117727132184734'),
    manifest(71, '3982364535202188842'),
  ]);
  const csNames = new Set(
    cs.entries
      .filter(e => !e.directory && !e.linktarget)
      .map(e => e.name.slice('cstrike/'.length).toLowerCase())
  );
  const valveEntries = new Map();
  for (const m of [valve, support])
    for (const entry of m.entries) {
      if (!entry.directory && !entry.linktarget && entry.name.toLowerCase().startsWith('valve/')) {
        const key = entry.name.toLowerCase();
        if (!valveEntries.has(key)) valveEntries.set(key, { ...entry, depot: m.depot, manifestGid: m.gid });
      }
    }
  const selected = new Map();
  const add = (rel, reason, priority) => {
    rel = relativeResource(rel);
    if (csNames.has(rel.toLowerCase())) return;
    const entry = valveEntries.get(('valve/' + rel).toLowerCase());
    if (
      entry &&
      (!selected.has(entry.name.toLowerCase()) || selected.get(entry.name.toLowerCase()).priority > priority)
    ) {
      selected.set(entry.name.toLowerCase(), { ...entry, reason, priority });
    }
  };

  // 第一批先补 ReGameDLL 进图就得预载的东西，还有引擎自己的基础界面。
  for (const rel of [
    'models/hgibs.mdl',
    'models/agibs.mdl',
    'models/germangibs.mdl',
    'sound/common/null.wav',
    'sound/common/bodydrop3.wav',
    'sound/common/bodydrop4.wav',
    'sound/items/suitchargeok1.wav',
    'sound/items/gunpickup2.wav',
    ...[1, 2, 3, 4, 5].map(n => `sound/weapons/ric${n}.wav`),
    'sound/weapons/ric_metal-1.wav',
    'sound/weapons/ric_metal-2.wav',
    'sound/weapons/ric_conc-1.wav',
    'sound/weapons/ric_conc-2.wav',
    'gfx.wad',
    'decals.wad',
    'delta.lst',
    'gfx/palette.lmp',
  ])
    add(rel, 'world-and-engine-core', 0);

  const dlls = path.join(workspace, 'work/regamedll/ReGameDLL_CS-master/regamedll/dlls');
  for (const name of ['world.cpp', 'client.cpp']) {
    for (const rel of extractPrecache(path.join(dlls, name))) add(rel, `ReGameDLL ${name} precache`, 1);
  }
  // 这里只要 gfx 根目录的界面资源。学校的天空另做，别把 env/ 也带上。
  for (const entry of valveEntries.values())
    if (/^valve\/gfx\/[^/]+$/i.test(entry.name)) add(entry.name.slice(6), 'base-gfx-and-fonts', 2);
  const resources = JSON.parse(await fsp.readFile(path.join(workspace, 'work/resource-paths.json'), 'utf8'));
  for (const rel of resources) add(rel, 'resource-paths fallback absent from cstrike', 3);
  return {
    entries: [...selected.values()].sort((a, b) => a.priority - b.priority || a.name.localeCompare(b.name)),
    manifests: [valve, support].map(({ entries, ...m }) => m),
    csManifest: { depot: cs.depot, gid: cs.gid, sha256: cs.sha256 },
  };
}

async function verifiedBuffer(entry) {
  const attempts = [];
  for (const root of [stagingRoot, installedRoot]) {
    const source = safePath(root, entry.name);
    try {
      const bytes = await fsp.readFile(source);
      if (bytes.length === entry.size && sha1(bytes) === entry.sha1) return { source, bytes };
      attempts.push({
        source,
        status: bytes.length !== entry.size ? 'size_mismatch' : 'sha1_mismatch',
        size: bytes.length,
      });
    } catch (e) {
      attempts.push({
        source,
        status: e.code === 'ENOENT' ? 'missing' : 'read_error',
        error: e.code || e.message,
      });
    }
  }
  return { attempts };
}

async function saveAtomic(file, value) {
  await fsp.mkdir(path.dirname(file), { recursive: true });
  const temp = file + '.tmp';
  await fsp.writeFile(temp, JSON.stringify(value, null, 2) + '\n');
  await fsp.rename(temp, file);
}

async function run(batch, size, listOnly) {
  if (!Number.isInteger(batch) || batch < 0 || !Number.isInteger(size) || size < 1 || size > 60)
    throw Error('Batch must be >=0 and size 1..60');
  const { entries, manifests, csManifest } = await selection();
  if (listOnly)
    return {
      selectedCount: entries.length,
      batches: Math.ceil(entries.length / size),
      priorityCounts: Object.fromEntries(
        [0, 1, 2, 3].map(p => [p, entries.filter(e => e.priority === p).length])
      ),
      head: entries.slice(0, 60).map(e => ({ name: e.name, size: e.size, reason: e.reason })),
    };
  const start = batch * size,
    stop = Math.min(entries.length, start + size);
  if (start >= entries.length) throw Error(`Batch ${batch} begins past ${entries.length} selected resources`);
  let report, snapshot;
  try {
    report = JSON.parse(await fsp.readFile(reportPath, 'utf8'));
  } catch (e) {
    if (e.code !== 'ENOENT') throw e;
  }
  if (!report || report.manifestSha256 !== manifests[0].sha256 || report.selectedCount !== entries.length)
    report = {
      createdAt: new Date().toISOString(),
      manifestSha256: manifests[0].sha256,
      manifests,
      csManifest,
      selectedCount: entries.length,
      batchResults: {},
    };
  try {
    snapshot = JSON.parse(await fsp.readFile(snapshotPath, 'utf8'));
  } catch (e) {
    if (e.code !== 'ENOENT') throw e;
  }
  snapshot ||= { exportDir, manifests, files: [] };
  const selectedNames = new Set(entries.map(e => e.name.toLowerCase()));
  const saved = new Map(
    snapshot.files.filter(e => selectedNames.has(e.name.toLowerCase())).map(e => [e.name.toLowerCase(), e])
  );
  const results = [];
  for (let i = start; i < stop; i++) {
    const entry = entries[i],
      result = {
        name: entry.name,
        depot: entry.depot,
        manifestGid: entry.manifestGid,
        expectedSize: entry.size,
        expectedSha1: entry.sha1,
        reason: entry.reason,
      };
    const data = await verifiedBuffer(entry);
    if (!data.bytes) {
      result.status = data.attempts.find(a => a.status !== 'missing')?.status || 'missing';
      result.attempts = data.attempts;
      results.push(result);
      continue;
    }
    const target = safePath(exportDir, entry.name);
    await fsp.mkdir(path.dirname(target), { recursive: true });
    await fsp.writeFile(target, data.bytes);
    const written = await fsp.readFile(target);
    if (written.length !== entry.size || sha1(written) !== entry.sha1)
      throw Error('Post-write mismatch: ' + entry.name);
    Object.assign(result, {
      status: 'verified',
      source: data.source,
      file: target,
      computedSize: written.length,
      computedSha1: sha1(written),
    });
    saved.set(entry.name.toLowerCase(), result);
    results.push(result);
  }
  report.batchResults[batch] = { start, stop, checkedAt: new Date().toISOString(), results };
  const checked = new Map();
  for (const batchResult of Object.values(report.batchResults)) {
    for (const result of batchResult.results) checked.set(result.name.toLowerCase(), result);
  }
  report.files = [...checked.values()];
  report.checkedCount = report.files.length;
  report.summary = {};
  for (const { status } of report.files) report.summary[status] = (report.summary[status] || 0) + 1;
  snapshot.createdAt = new Date().toISOString();
  snapshot.exportDir = exportDir;
  snapshot.manifests = manifests;
  snapshot.files = [...saved.values()].sort((a, b) => a.name.localeCompare(b.name));
  snapshot.selectedCount = entries.length;
  snapshot.verifiedCount = snapshot.files.length;
  snapshot.guarantee =
    'Every exported file is a complete buffer matching its SteamCMD-cached manifest size and SHA-1; post-write bytes were rechecked. Manifest signature not independently authenticated.';
  await saveAtomic(reportPath, report);
  await saveAtomic(snapshotPath, snapshot);
  return {
    batch,
    start,
    stop,
    checked: results.length,
    verified: results.filter(r => r.status === 'verified').length,
    selectedCount: entries.length,
    checkedTotal: report.checkedCount,
    summary: report.summary,
    snapshot: snapshotPath,
    report: reportPath,
  };
}

async function main(args) {
  let batch = 0,
    size = 60,
    list = false;
  for (let i = 0; i < args.length; i++) {
    if (args[i] === '--batch') batch = Number(args[++i]);
    else if (args[i] === '--size') size = Number(args[++i]);
    else if (args[i] === '--list') list = true;
    else throw Error('Usage: node export-valve-shared.cjs [--list] [--batch N] [--size 1..60]');
  }
  console.log(JSON.stringify(await run(batch, size, list), null, 2));
}

if (require.main === module)
  main(process.argv.slice(2)).catch(e => {
    console.error(e.stack || e.message);
    process.exitCode = 1;
  });
module.exports = { selection, verifiedBuffer, run };
