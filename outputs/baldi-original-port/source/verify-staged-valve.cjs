#!/usr/bin/env node
'use strict';
// 只读 SteamCMD 缓存里的明文清单。按下面两份格式说明独立解析，不依赖 npm 包。
// https://github.com/SteamRE/SteamKit/blob/master/SteamKit2/SteamKit2/Types/DepotManifest.cs
// https://github.com/SteamTracking/Protobufs/blob/master/steam/content_manifest.proto
// 这里只比对缓存清单里的大小和 SHA-1，没有另验 Valve 的清单签名，也不授予游戏许可。
const fs = require('node:fs');
const fsp = require('node:fs/promises');
const path = require('node:path');
const crypto = require('node:crypto');
const MAGIC = { payload: 0x71f617d0, metadata: 0x1f4812be, signature: 0x1b81b817, end: 0x32c415ab };

function varint(buf, state) {
  let value = 0n;
  for (let shift = 0n; shift < 70n; shift += 7n) {
    if (state.pos >= buf.length) throw Error('Truncated protobuf varint');
    const byte = buf[state.pos++];
    value |= BigInt(byte & 127) << shift;
    if (!(byte & 128)) return value;
  }
  throw Error('Overlong protobuf varint');
}

function number(value, name) {
  const n = Number(value);
  if (!Number.isSafeInteger(n) || n < 0) throw Error('Unsafe integer: ' + name);
  return n;
}

function fields(buf) {
  const result = new Map(),
    state = { pos: 0 };
  while (state.pos < buf.length) {
    const tag = number(varint(buf, state), 'tag'),
      id = tag >>> 3,
      wire = tag & 7;
    if (!id) throw Error('Invalid protobuf field zero');
    let value;
    if (wire === 0) value = varint(buf, state);
    else if (wire === 2) {
      const length = number(varint(buf, state), 'length');
      if (state.pos + length > buf.length) throw Error('Truncated protobuf bytes');
      value = buf.subarray(state.pos, state.pos + length);
      state.pos += length;
    } else if (wire === 1 || wire === 5) {
      const size = wire === 1 ? 8 : 4;
      if (state.pos + size > buf.length) throw Error('Truncated protobuf fixed field');
      value = wire === 1 ? buf.readBigUInt64LE(state.pos) : BigInt(buf.readUInt32LE(state.pos));
      state.pos += size;
    } else throw Error('Unsupported protobuf wire type ' + wire);
    if (!result.has(id)) result.set(id, []);
    result.get(id).push(value);
  }
  return result;
}

function one(message, id, fallback = 0n) {
  return message.get(id)?.[0] ?? fallback;
}

function str(message, id) {
  const bytes = one(message, id, Buffer.alloc(0));
  if (!Buffer.isBuffer(bytes)) throw Error('Expected text field');
  return bytes.toString('utf8');
}

function crc32(buf) {
  let crc = 0xffffffff;
  for (const b of buf) {
    crc ^= b;
    for (let i = 0; i < 8; i++) crc = (crc >>> 1) ^ (crc & 1 ? 0xedb88320 : 0);
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function safeFilename(raw) {
  const name = raw.replaceAll('\\', '/');
  if (
    !name ||
    /[\x00-\x1f:]/.test(name) ||
    name.startsWith('/') ||
    name.split('/').some(p => !p || p === '.' || p === '..')
  )
    throw Error('Unsafe manifest filename');
  return name;
}

function parseManifest(buffer, origin = '') {
  let pos = 0,
    ended = false;
  const sections = new Map();
  while (pos + 4 <= buffer.length) {
    const magic = buffer.readUInt32LE(pos);
    pos += 4;
    if (magic === MAGIC.end) {
      ended = true;
      break;
    }
    if (![MAGIC.payload, MAGIC.metadata, MAGIC.signature].includes(magic))
      throw Error('Unsupported manifest section 0x' + magic.toString(16));
    if (sections.has(magic) || pos + 4 > buffer.length) throw Error('Duplicate/truncated manifest section');
    const lengthPos = pos,
      length = buffer.readUInt32LE(pos);
    pos += 4;
    if (pos + length > buffer.length) throw Error('Truncated manifest section');
    sections.set(magic, {
      body: buffer.subarray(pos, pos + length),
      crcBytes: buffer.subarray(lengthPos, pos + length),
    });
    pos += length;
  }
  if (!ended || pos !== buffer.length || sections.size !== 3) throw Error('Incomplete manifest framing');
  const metadata = fields(sections.get(MAGIC.metadata).body),
    encrypted = one(metadata, 4) !== 0n;
  if (encrypted)
    throw Error('Encrypted filenames are not accepted; let SteamCMD populate its plaintext cache');
  const depot = number(one(metadata, 1), 'depot'),
    gid = one(metadata, 2).toString();
  const expected = path.basename(origin).match(/^(\d+)_(\d+)\.manifest$/i);
  if (expected && (depot !== +expected[1] || gid !== expected[2]))
    throw Error('Manifest metadata does not match its cache filename');
  const clearCrc = number(one(metadata, 9), 'clear CRC'),
    actualCrc = crc32(sections.get(MAGIC.payload).crcBytes);
  if (clearCrc !== 0 && clearCrc !== actualCrc) throw Error('Manifest plaintext payload CRC mismatch');
  const payload = fields(sections.get(MAGIC.payload).body),
    entries = [],
    seen = new Set();
  for (const bytes of payload.get(1) || []) {
    if (!Buffer.isBuffer(bytes)) throw Error('Invalid file mapping');
    const mapping = fields(bytes),
      name = safeFilename(str(mapping, 1)),
      flags = number(one(mapping, 3), 'flags');
    const key = name.toLowerCase();
    if (seen.has(key)) throw Error('Duplicate manifest path: ' + name);
    seen.add(key);
    const sha = one(mapping, 5, Buffer.alloc(0)),
      size = number(one(mapping, 2), 'file size');
    const directory = (flags & 64) !== 0,
      linktarget = str(mapping, 7);
    if (!Buffer.isBuffer(sha) || (!directory && !linktarget && sha.length !== 20))
      throw Error('Invalid file content SHA-1: ' + name);
    entries.push({
      name,
      size,
      sha1: sha.toString('hex'),
      flags,
      directory,
      linktarget,
      chunks: (mapping.get(6) || []).length,
    });
  }
  return {
    depot,
    gid,
    created: number(one(metadata, 3), 'creation time'),
    bytes: buffer.length,
    sha256: crypto.createHash('sha256').update(buffer).digest('hex'),
    payloadCrcChecked: clearCrc !== 0,
    signatureAuthentication: 'NOT_INDEPENDENTLY_VERIFIED; source is existing SteamCMD depotcache',
    entries,
  };
}

function assetSelection(name) {
  // 只挑 CS / HL 的游戏资源，略过原地图、战役媒体和程序。
  // 根目录的 WAD、字库和菜单要留，少了它们 Xash 连校门口都进不去。
  return (
    /^(cstrike|valve)\/(?:models|sound|sprites|gfx|events|resource)\//i.test(name) ||
    /^(cstrike|valve)\/[^/]+\.(?:wad|res|txt|lst|ico|tga|bmp|lmp|fnt)$/i.test(name)
  );
}

function category(name) {
  if (/^cstrike\/models\//i.test(name)) return 'cstrike_models';
  if (/^cstrike\/sound\//i.test(name)) return 'cstrike_sound';
  if (/^cstrike\//i.test(name)) return 'cstrike_ui_and_other';
  if (/^valve\/models\//i.test(name)) return 'valve_models';
  if (/^valve\/sound\//i.test(name)) return 'valve_sound';
  return 'valve_ui_and_other';
}

function inside(root, filename) {
  const target = path.resolve(root, filename),
    relative = path.relative(root, target);
  if (relative === '..' || relative.startsWith('..' + path.sep) || path.isAbsolute(relative))
    throw Error('Path escapes source root');
  return target;
}

async function hashStable(file) {
  let handle;
  try {
    handle = await fsp.open(file, 'r');
    const before = await handle.stat();
    if (!before.isFile()) return { status: 'not_regular_file' };
    const hash = crypto.createHash('sha1'),
      chunk = Buffer.allocUnsafe(1024 * 1024);
    let offset = 0;
    for (;;) {
      const { bytesRead } = await handle.read(chunk, 0, chunk.length, offset);
      if (!bytesRead) break;
      hash.update(chunk.subarray(0, bytesRead));
      offset += bytesRead;
    }
    const after = await handle.stat();
    if (
      before.size !== after.size ||
      before.mtimeMs !== after.mtimeMs ||
      before.ctimeMs !== after.ctimeMs ||
      offset !== after.size
    )
      return { status: 'changed_during_read', size: after.size };
    return { status: 'hashed', size: after.size, sha1: hash.digest('hex'), mtimeMs: after.mtimeMs };
  } catch (e) {
    return { status: e.code === 'ENOENT' ? 'missing' : 'read_error', error: e.code || e.message };
  } finally {
    await handle?.close();
  }
}

async function verifyFile(entry, roots) {
  const attempts = [];
  for (const root of roots) {
    const file = inside(root, entry.name);
    let stat;
    try {
      stat = await fsp.stat(file);
    } catch (e) {
      attempts.push({ file, status: e.code === 'ENOENT' ? 'missing' : 'read_error', error: e.code });
      continue;
    }
    if (!stat.isFile() || stat.size !== entry.size) {
      attempts.push({ file, status: stat.isFile() ? 'size_mismatch' : 'not_regular_file', size: stat.size });
      continue;
    }
    const actual = await hashStable(file);
    if (actual.status === 'hashed' && actual.size === entry.size && actual.sha1 === entry.sha1)
      return {
        ...entry,
        status: 'verified',
        file,
        computedSize: actual.size,
        computedSha1: actual.sha1,
        observedMtimeMs: actual.mtimeMs,
      };
    attempts.push({ file, ...actual, status: actual.status === 'hashed' ? 'sha1_mismatch' : actual.status });
  }
  const meaningful = attempts.find(a => a.status !== 'missing');
  return { ...entry, status: meaningful?.status || 'missing', attempts };
}

// 导入时直接写这个函数返回的 Buffer。SteamCMD 还可能挪文件，
// 通过校验之后再按原路径打开一次，读到的就未必是同一份了。

async function readVerified(entry) {
  if (!entry.file || entry.status !== 'verified') throw Error('Expected a verified report entry');
  const bytes = await fsp.readFile(entry.file);
  if (bytes.length !== entry.size || crypto.createHash('sha1').update(bytes).digest('hex') !== entry.sha1)
    throw Error('Staged data changed since verification: ' + entry.name);
  return bytes;
}

async function listFiles(dir) {
  const files = [];
  for (const entry of await fsp.readdir(dir, { withFileTypes: true })) {
    const file = path.join(dir, entry.name);
    if (entry.isSymbolicLink()) throw Error('Symbolic links are not allowed in verified snapshot: ' + file);
    if (entry.isDirectory()) files.push(...(await listFiles(file)));
    else if (entry.isFile()) files.push(file);
    else throw Error('Nonregular snapshot file: ' + file);
  }
  return files;
}

async function exportVerified(report, exportDir, workspace) {
  const allowedRoot = path.resolve(workspace, 'work'),
    relative = path.relative(allowedRoot, exportDir);
  if (!relative || relative === '..' || relative.startsWith('..' + path.sep) || path.isAbsolute(relative))
    throw Error('--export must be a child directory of workspace/work');
  const stagedRoot = path.join(workspace, 'work/cs-official-server');
  if (
    exportDir === stagedRoot ||
    exportDir.startsWith(stagedRoot + path.sep) ||
    exportDir === path.join(workspace, 'work/steamcmd') ||
    exportDir.startsWith(path.join(workspace, 'work/steamcmd') + path.sep)
  )
    throw Error('Cannot export into a SteamCMD/download directory');
  await fsp.mkdir(exportDir, { recursive: true });
  const expected = new Map(report.files.map(e => [e.name.toLowerCase(), e]));
  // 复用旧文件也得跟这份清单对上。遇到陌生文件或内容不符就报错停下，原样留下。
  for (const file of await listFiles(exportDir)) {
    const relativeName = path.relative(exportDir, file).replaceAll(path.sep, '/');
    if (relativeName === 'verified-snapshot.json') continue;
    const entry = expected.get(relativeName.toLowerCase());
    if (!entry) throw Error('Unknown pre-existing snapshot file: ' + relativeName);
    const existing = await fsp.readFile(file);
    if (
      existing.length !== entry.size ||
      crypto.createHash('sha1').update(existing).digest('hex') !== entry.sha1
    )
      throw Error('Invalid pre-existing snapshot file: ' + relativeName);
  }
  const skipped = [];
  for (const entry of report.files.filter(e => e.status === 'verified')) {
    let bytes;
    try {
      bytes = await readVerified(entry);
    } catch (e) {
      skipped.push({ name: entry.name, reason: e.message });
      continue;
    }
    const target = inside(exportDir, entry.name);
    await fsp.mkdir(path.dirname(target), { recursive: true });
    // 写刚才验过的字节。
    await fsp.writeFile(target, bytes);
  }
  const files = [];
  for (const file of await listFiles(exportDir)) {
    const name = path.relative(exportDir, file).replaceAll(path.sep, '/');
    if (name === 'verified-snapshot.json') continue;
    const entry = expected.get(name.toLowerCase()),
      actual = await hashStable(file);
    if (!entry || actual.status !== 'hashed' || actual.size !== entry.size || actual.sha1 !== entry.sha1)
      throw Error('Export post-write verification failed: ' + name);
    files.push({
      name,
      file,
      depot: entry.depot,
      manifestGid: entry.manifestGid,
      source: entry.file || null,
      expectedSize: entry.size,
      expectedSha1: entry.sha1,
      computedSize: actual.size,
      computedSha1: actual.sha1,
      status: 'verified',
    });
  }
  const snapshot = {
    createdAt: new Date().toISOString(),
    exportDir,
    guarantee:
      'Every exported file is the exact buffer verified by size and SHA-1 against a SteamCMD cached manifest. Post-write hashes also match.',
    signatureAuthentication: report.assurance,
    manifests: report.manifests,
    selectedCount: report.selectedCount,
    verifiedCount: files.length,
    completeSelection: files.length === report.selectedCount,
    skippedDuringExport: skipped,
    files,
  };
  const snapshotPath = path.join(exportDir, 'verified-snapshot.json');
  await fsp.writeFile(snapshotPath, JSON.stringify(snapshot, null, 2) + '\n');
  return {
    directory: exportDir,
    snapshot: snapshotPath,
    verifiedFiles: files.length,
    bytes: files.reduce((sum, e) => sum + e.expectedSize, 0),
    completeSelection: snapshot.completeSelection,
    skippedDuringExport: skipped,
  };
}

// 每轮只从本机 CS 暂存目录里核对一批 100 个文件，记好进度再走下一批。
// 这段不启动下载器，也不启动游戏。

async function verifyCstrikeBatch(options = {}) {
  const workspace = path.resolve(options.workspace || path.resolve(__dirname, '../../..'));
  const exportDir = path.resolve(options.exportDir || path.join(workspace, 'work/cs-verified-data'));
  const batchSize = options.size || 100,
    batch = options.batch || 0;
  if (
    !Number.isInteger(batchSize) ||
    batchSize < 1 ||
    batchSize > 200 ||
    !Number.isInteger(batch) ||
    batch < 0
  )
    throw Error('Invalid batch/size');
  const manifestPath = path.join(workspace, 'work/steamcmd/depotcache/11_3018093494972814332.manifest');
  const manifest = parseManifest(await fsp.readFile(manifestPath), manifestPath);
  const entries = manifest.entries.filter(e => !e.directory && !e.linktarget && assetSelection(e.name));
  const staging = path.join(workspace, 'work/cs-official-server/steamapps/downloading/10');
  const reportPath = path.join(
    workspace,
    'outputs/baldi-original-port/logs/staged-cstrike-verification.json'
  );
  const snapshotPath = path.join(exportDir, 'verified-snapshot.json');
  let report, snapshot;
  try {
    report = JSON.parse(await fsp.readFile(reportPath, 'utf8'));
  } catch (e) {
    if (e.code !== 'ENOENT') throw e;
  }
  if (!report || report.manifestSha256 !== manifest.sha256 || !report.batchResults)
    report = {
      createdAt: new Date().toISOString(),
      manifestPath,
      manifestGid: manifest.gid,
      manifestSha256: manifest.sha256,
      selectedCount: entries.length,
      batchResults: {},
    };
  try {
    snapshot = JSON.parse(await fsp.readFile(snapshotPath, 'utf8'));
  } catch (e) {
    if (e.code !== 'ENOENT') throw e;
  }
  snapshot ||= { exportDir, manifests: [], files: [] };
  const saved = new Map(snapshot.files.map(e => [e.name, e]));
  const start = batch * batchSize,
    stop = Math.min(entries.length, start + batchSize);
  if (start >= entries.length) throw Error('Batch begins past end of CS manifest');
  const results = [];
  for (let i = start; i < stop; i++) {
    const entry = entries[i],
      source = inside(staging, entry.name),
      target = inside(exportDir, entry.name);
    const result = {
      name: entry.name,
      source,
      expectedSize: entry.size,
      expectedSha1: entry.sha1,
      depot: manifest.depot,
      manifestGid: manifest.gid,
    };
    try {
      const bytes = await fsp.readFile(source);
      result.computedSize = bytes.length;
      result.computedSha1 = crypto.createHash('sha1').update(bytes).digest('hex');
      result.status =
        bytes.length !== entry.size
          ? 'size_mismatch'
          : result.computedSha1 !== entry.sha1
            ? 'sha1_mismatch'
            : 'verified';
      if (result.status === 'verified') {
        await fsp.mkdir(path.dirname(target), { recursive: true });
        // 直接写核过的 Buffer，别改成 copyFile。
        await fsp.writeFile(target, bytes);
        const output = await fsp.readFile(target);
        if (
          output.length !== entry.size ||
          crypto.createHash('sha1').update(output).digest('hex') !== entry.sha1
        )
          throw Error('Post-write hash mismatch');
        saved.set(entry.name, { ...result, file: target });
      }
    } catch (e) {
      result.status = e.code === 'ENOENT' ? 'missing' : 'read_or_write_error';
      result.error = e.code || e.message;
    }
    results.push(result);
  }
  report.batchResults[batch] = { start, stop, checkedAt: new Date().toISOString(), results };
  const byName = new Map();
  for (const batchResult of Object.values(report.batchResults)) {
    for (const result of batchResult.results) byName.set(result.name, result);
  }
  report.files = [...byName.values()];
  report.checkedCount = report.files.length;
  report.summary = {};
  for (const { status } of report.files) report.summary[status] = (report.summary[status] || 0) + 1;
  report.completeCstrike =
    report.checkedCount === entries.length && report.summary.verified === entries.length;
  snapshot.files = [...saved.values()].sort((a, b) => a.name.localeCompare(b.name));
  snapshot.createdAt = new Date().toISOString();
  snapshot.verifiedCount = snapshot.files.length;
  snapshot.selectedCount =
    entries.length + snapshot.files.filter(file => !file.name.toLowerCase().startsWith('cstrike/')).length;
  snapshot.completeCstrike = report.completeCstrike;
  snapshot.completeSelection = report.completeCstrike;
  snapshot.selection =
    'CS manifest data selection plus previously verified shared files; not a complete Half-Life depot';
  snapshot.guarantee =
    'Each file is the same buffer verified against a SteamCMD-cached manifest by size and SHA-1, written and rehashed. Manifest signature not independently authenticated.';
  if (!(snapshot.manifests || []).some(m => m.depot === 11))
    (snapshot.manifests ||= []).push({ ...manifest, entries: undefined, manifestPath });
  await fsp.mkdir(path.dirname(reportPath), { recursive: true });
  await fsp.mkdir(exportDir, { recursive: true });
  // 每批跑完再原子替换进度文件。共用同一个临时文件名，一次只跑一批。
  for (const [file, value] of [
    [reportPath, report],
    [snapshotPath, snapshot],
  ]) {
    await fsp.writeFile(file + '.tmp', JSON.stringify(value, null, 2) + '\n');
    await fsp.rename(file + '.tmp', file);
  }
  return {
    batch,
    start,
    stop,
    checked: results.length,
    verified: results.filter(r => r.status === 'verified').length,
    checkedTotal: report.checkedCount,
    selectedCount: entries.length,
    summary: report.summary,
    completeCstrike: report.completeCstrike,
    snapshotFiles: snapshot.files.length,
    snapshot: snapshotPath,
    report: reportPath,
  };
}

async function main(argv) {
  const options = {};
  let allCstrike = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--workspace') options.workspace = argv[++i];
    else if (argv[i] === '--export') options.exportDir = argv[++i];
    else if (argv[i] === '--batch') options.batch = Number(argv[++i]);
    else if (argv[i] === '--size') options.size = Number(argv[++i]);
    else if (argv[i] === '--all-cstrike') allCstrike = true;
    else
      throw Error(
        'Usage: node verify-staged-valve.cjs [--workspace PATH] [--export DIR] [--batch 0..9] [--size 100] [--all-cstrike]'
      );
  }
  if (allCstrike) {
    for (let batch = 0; ; batch++) {
      const r = await verifyCstrikeBatch({ ...options, batch });
      console.log(JSON.stringify(r));
      if (r.stop >= r.selectedCount) break;
    }
  } else console.log(JSON.stringify(await verifyCstrikeBatch(options), null, 2));
}

module.exports = {
  parseManifest,
  assetSelection,
  hashStable,
  verifyFile,
  readVerified,
  exportVerified,
  verifyCstrikeBatch,
  main,
};
if (require.main === module)
  main(process.argv.slice(2)).catch(e => {
    console.error(e.stack || e.message);
    process.exitCode = 1;
  });
