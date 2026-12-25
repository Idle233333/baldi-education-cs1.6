'use strict';

// 只核对 launchfix 这批新增文件的内容。旧清单用来对账，不把整套纹理和模型再搬一遍。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const { parseManifest } = require('./verify-staged-valve.cjs');

const base = path.resolve(__dirname, '..');
const workspace = path.resolve(base, '../..');
const launchRoot = path.join(workspace, 'work/cs-verified-launchfix');
const combinedRoot = path.join(workspace, 'work/cs-verified-combined');
const runtimeRoot = path.join(base, 'runtime');
const snapshotPath = path.join(launchRoot, 'verified-snapshot.json');
const combinedPath = path.join(combinedRoot, 'verified-snapshot.json');
const installedSnapshotPath = path.join(base, 'original/valve-verified-snapshot.json');
const launchProvenancePath = path.join(base, 'original/valve-launchfix-provenance.json');
const importProvenancePath = path.join(base, 'valve-data-provenance.json');
const manifestPath = path.join(workspace, 'work/steamcmd/depotcache/1_2667117727132184734.manifest');
const sha1 = data => crypto.createHash('sha1').update(data).digest('hex');
const sha256 = data => crypto.createHash('sha256').update(data).digest('hex');
const fold = value => value.toLowerCase();

function within(root, target) {
  const relative = path.relative(root, target);
  if (relative === '..' || relative.startsWith('..' + path.sep) || path.isAbsolute(relative)) {
    throw Error('Path escapes workspace or allowed root: ' + target);
  }
  return target;
}

function noLinks(target, missing = false) {
  within(workspace, target);
  let current = workspace;
  const components = path.relative(workspace, target).split(path.sep).filter(Boolean);
  for (const component of ['', ...components]) {
    if (component) current = path.join(current, component);
    let stat;
    try {
      stat = fs.lstatSync(current);
    } catch (error) {
      if (missing && error.code === 'ENOENT') return;
      throw error;
    }
    if (stat.isSymbolicLink()) throw Error('Symlink/junction refused: ' + current);
    if (current !== target && !stat.isDirectory()) throw Error('Non-directory ancestor: ' + current);
  }
  within(fs.realpathSync(workspace), fs.realpathSync(target));
}

function regular(file) {
  noLinks(file);
  if (!fs.statSync(file).isFile()) throw Error('Expected regular file: ' + file);
  return file;
}

function nameOf(value, launchOnly = false) {
  if (typeof value !== 'string' || value !== value.trim()) throw Error('Invalid asset name');
  const name = value.replaceAll('\\', '/');
  if (path.posix.isAbsolute(name) || path.win32.isAbsolute(name) || !/^(?:valve|cstrike)\//i.test(name)) {
    throw Error('Unexpected asset path: ' + name);
  }
  const parts = name.split('/');
  if (
    parts.some(
      part =>
        !part || part === '.' || part === '..' || /[<>:"|?*\x00-\x1f\x7f]/.test(part) || /[. ]$/.test(part)
    )
  ) {
    throw Error('Unsafe asset path: ' + name);
  }
  if (
    launchOnly &&
    (!/^valve\/(?:models|sound|sprites|resource|gfx|events)\//i.test(name) ||
      !/\.(?:mdl|spr|wav|txt|wad|bmp|tga|res)$/i.test(name))
  )
    throw Error('Unexpected launchfix file: ' + name);
  if (/\.(?:exe|dll|com|bat|cmd|ps1|vbs|js|cjs|mjs|amxx|lnk|asi)$/i.test(name))
    throw Error('Executable/code asset refused: ' + name);
  return parts.join('/');
}

function asset(root, name) {
  return within(root, path.join(root, ...name.split('/')));
}

function json(file) {
  return JSON.parse(fs.readFileSync(regular(file), 'utf8'));
}

function sameHash(file, data) {
  if (!fs.existsSync(file)) return false;
  regular(file);
  const previous = fs.readFileSync(file);
  return previous.length === data.length && sha1(previous) === sha1(data);
}

function writeIfChanged(file, data, dryRun) {
  noLinks(path.dirname(file), true);
  if (fs.existsSync(file) && sameHash(file, data)) return false;
  if (dryRun) return true;
  fs.mkdirSync(path.dirname(file), { recursive: true });
  noLinks(path.dirname(file));
  noLinks(file, true);
  const temporary = within(
    workspace,
    path.join(
      path.dirname(file),
      '.launchfix-' + process.pid + '-' + crypto.randomBytes(6).toString('hex') + '.tmp'
    )
  );
  try {
    fs.writeFileSync(temporary, data, { flag: 'wx' });
    fs.renameSync(temporary, file);
  } finally {
    if (fs.existsSync(temporary)) fs.unlinkSync(temporary);
  }
  if (!sameHash(file, data)) throw Error('Post-write check failed: ' + file);
  return true;
}

function originKey(item) {
  return [item.snapshot, item.file, item.expectedSha1].map(x => fold(String(x || ''))).join('|');
}

function addOrigin(target, origin) {
  if (!Array.isArray(target.sources)) target.sources = [];
  if (!target.sources.some(item => originKey(item) === originKey(origin))) target.sources.push(origin);
}

function main() {
  if (process.argv.length > 3 || (process.argv[2] && process.argv[2] !== '--dry-run'))
    throw Error('Usage: node record-launchfix.cjs [--dry-run]');
  const dryRun = process.argv[2] === '--dry-run';
  [
    base,
    launchRoot,
    combinedRoot,
    runtimeRoot,
    path.dirname(installedSnapshotPath),
    path.dirname(manifestPath),
  ].forEach(regularDir => {
    noLinks(regularDir);
    if (!fs.statSync(regularDir).isDirectory()) throw Error('Missing directory: ' + regularDir);
  });
  const launchBytes = fs.readFileSync(regular(snapshotPath));
  const launch = JSON.parse(launchBytes.toString('utf8'));
  const combined = json(combinedPath);
  const imported = json(importProvenancePath);
  const depot = parseManifest(fs.readFileSync(regular(manifestPath)), manifestPath);
  if (depot.depot !== 1 || depot.gid !== '2667117727132184734')
    throw Error('Unexpected official cached depot identity');
  if (
    !Array.isArray(launch.files) ||
    launch.files.length !== 32 ||
    launch.verifiedCount !== 32 ||
    launch.selectedCount !== 32 ||
    launch.completeSelection !== true
  ) {
    throw Error('Launchfix snapshot is not the finished 32/32 export');
  }
  if (
    !Array.isArray(launch.manifests) ||
    !launch.manifests.some(
      m => Number(m.depot) === 1 && String(m.gid) === depot.gid && m.sha256 === depot.sha256
    )
  ) {
    throw Error('Launchfix snapshot does not identify this cached depot manifest');
  }
  if (
    !Array.isArray(combined.files) ||
    !Array.isArray(combined.sources) ||
    !Array.isArray(combined.manifests) ||
    !Array.isArray(imported.files) ||
    !imported.verification
  ) {
    throw Error('Existing combined or import inventory has unexpected shape');
  }
  if (
    combined.verifiedCount !== combined.files.length ||
    !Number.isSafeInteger(combined.selectedCount) ||
    combined.selectedCount < combined.files.length ||
    combined.completeSelection !== false
  ) {
    throw Error('Existing partial-selection counts are inconsistent');
  }
  // 先前缺的 138 项不在这次补丁里。更新来源时别顺手把这笔账抹掉。
  const unverifiedBefore = combined.selectedCount - combined.files.length;
  if (unverifiedBefore !== 138)
    throw Error('Expected to preserve the 138 unverified selections; found ' + unverifiedBefore);
  const manifestFiles = new Map(
    depot.entries.filter(e => !e.directory && !e.linktarget).map(e => [fold(e.name), e])
  );
  const combinedFiles = new Map(combined.files.map(e => [fold(nameOf(e.name)), e]));
  const importFiles = new Map(imported.files.map(e => [fold(nameOf(e.destination)), e]));
  if (combinedFiles.size !== combined.files.length || importFiles.size !== imported.files.length)
    throw Error('Duplicate path in existing inventories');
  const seen = new Set();
  const prepared = [];
  for (const entry of launch.files) {
    const name = nameOf(entry.name, true),
      key = fold(name);
    if (seen.has(key)) throw Error('Duplicate launchfix path: ' + name);
    seen.add(key);
    const original = manifestFiles.get(key);
    if (
      !original ||
      entry.status !== 'verified' ||
      Number(entry.depot) !== 1 ||
      String(entry.manifestGid) !== depot.gid ||
      entry.expectedSize !== original.size ||
      fold(String(entry.expectedSha1)) !== original.sha1
    ) {
      throw Error('Launchfix claim differs from official cached depot manifest: ' + name);
    }
    const inputFile = asset(launchRoot, name);
    if (entry.file && fold(path.resolve(entry.file)) !== fold(inputFile))
      throw Error('Unconfined declared launchfix file: ' + name);
    const data = fs.readFileSync(regular(inputFile));
    if (data.length !== original.size || sha1(data) !== original.sha1)
      throw Error('Launchfix buffer failed official size/SHA-1: ' + name);
    const old = combinedFiles.get(key);
    if (old && (old.expectedSize !== data.length || fold(old.expectedSha1) !== original.sha1))
      throw Error('Existing combined name has different official hash: ' + name);
    const combinedFile = asset(combinedRoot, name);
    if (fs.existsSync(combinedFile) && !sameHash(combinedFile, data))
      throw Error('Existing combined file has different hash: ' + name);
    const oldImport = importFiles.get(key);
    const digest256 = sha256(data);
    if (
      oldImport &&
      (oldImport.bytes !== data.length ||
        fold(oldImport.manifestSha1 || '') !== original.sha1 ||
        fold(oldImport.sha256 || '') !== digest256)
    ) {
      throw Error('Existing import provenance conflicts with launchfix: ' + name);
    }
    const runtimeFile = asset(runtimeRoot, name);
    const origin = {
      snapshot: snapshotPath,
      file: inputFile,
      originalSource: entry.sourceUrl || entry.effectiveUrl || entry.source || null,
      sourceUrl: entry.sourceUrl || null,
      sourceType: entry.sourceType || null,
      depot: 1,
      manifestGid: depot.gid,
      expectedSize: data.length,
      expectedSha1: original.sha1,
    };
    prepared.push({ name, key, data, old, oldImport, combinedFile, runtimeFile, origin, digest256 });
  }

  const newCount = prepared.filter(x => !x.old).length;
  for (const item of prepared) {
    writeIfChanged(item.combinedFile, item.data, dryRun);
    writeIfChanged(item.runtimeFile, item.data, dryRun);
    let entry = item.old;
    if (!entry) {
      entry = {
        name: item.name,
        file: item.combinedFile,
        expectedSize: item.data.length,
        expectedSha1: item.origin.expectedSha1,
        computedSize: item.data.length,
        computedSha1: item.origin.expectedSha1,
        depot: 1,
        manifestGid: depot.gid,
        depots: [1],
        manifestGids: [depot.gid],
        sources: [],
        status: 'verified',
      };
      combined.files.push(entry);
    }
    addOrigin(entry, item.origin);
    if (!item.oldImport) {
      const file = {
        game: 'valve',
        source: item.name,
        destination: item.name,
        bytes: item.data.length,
        sha256: item.digest256,
        depot: 1,
        manifestSha1: item.origin.expectedSha1,
        origins: entry.sources,
      };
      imported.files.push(file);
    } else {
      item.oldImport.origins = entry.sources;
    }
  }
  combined.files.sort((a, b) => a.name.localeCompare(b.name));
  combined.verifiedCount = combined.files.length;
  combined.selectedCount += newCount;
  combined.completeSelection = false;
  combined.selectedCountIsUpperBound = true;
  if (combined.selectedCount - combined.verifiedCount !== unverifiedBefore)
    throw Error('Unverified selection count changed');
  const source = combined.sources.find(item => fold(String(item.snapshot)) === fold(snapshotPath));
  if (!source) throw Error('Existing combined snapshot lacks launchfix source summary');
  const sourceUrls = [...new Set(launch.files.map(item => item.sourceUrl).filter(Boolean))];
  Object.assign(source, {
    createdAt: launch.createdAt,
    selectedCount: launch.selectedCount,
    verifiedCount: launch.verifiedCount,
    completeSelection: true,
    guarantee: launch.guarantee,
    signatureAuthentication: launch.signatureAuthentication,
    sourceUrls,
  });
  combined.duplicateCount =
    combined.sources.reduce((sum, item) => sum + item.verifiedCount, 0) - combined.files.length;
  if (combined.duplicateCount < 0) throw Error('Combined duplicate count is negative');
  combined.createdAt = new Date().toISOString();

  imported.verification = {
    ...imported.verification,
    method: combined.guarantee,
    manifests: combined.manifests,
    selectedCount: combined.selectedCount,
    verifiedCount: combined.verifiedCount,
  };
  imported.launchfix = {
    snapshot: snapshotPath,
    provenance: launchProvenancePath,
    selectedCount: launch.selectedCount,
    verifiedCount: launch.verifiedCount,
    sourceUrls,
  };
  imported.bytes = imported.files.reduce((sum, file) => sum + file.bytes, 0);
  const combinedBytes = Buffer.from(JSON.stringify(combined, null, 2) + '\n');
  const importedBytes = Buffer.from(JSON.stringify(imported, null, 2) + '\n');
  writeIfChanged(combinedPath, combinedBytes, dryRun);
  writeIfChanged(installedSnapshotPath, combinedBytes, dryRun);
  writeIfChanged(launchProvenancePath, launchBytes, dryRun);
  writeIfChanged(importProvenancePath, importedBytes, dryRun);
  console.log(
    JSON.stringify(
      {
        dryRun,
        launchfix: prepared.length,
        newlyRecorded: newCount,
        combinedVerified: combined.verifiedCount,
        selectedCount: combined.selectedCount,
        unverifiedSelections: unverifiedBefore,
        importedFiles: imported.files.length,
        sourceUrls: sourceUrls.length,
      },
      null,
      2
    )
  );
}

try {
  main();
} catch (error) {
  console.error('Incremental launchfix record failed: ' + (error.stack || error.message));
  process.exitCode = 1;
}
