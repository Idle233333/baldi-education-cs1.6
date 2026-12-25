'use strict';

// 等两边的快照都落完盘再合并。只读本地文件，不联网，也不执行导入内容。
// 所有写入都在按脚本位置算出的 work/cs-verified-combined 下。
const fs = require('node:fs');
const path = require('node:path');
const crypto = require('node:crypto');
const packageRoot = path.resolve(__dirname, '..');
const workspace = path.resolve(packageRoot, '../..');
const outputRoot = path.join(workspace, 'work', 'cs-verified-combined');
const sourceRoots = [
  path.join(workspace, 'work', 'cs-verified-data'),
  path.join(workspace, 'work', 'cs-verified-valve'),
  path.join(workspace, 'work', 'cs-verified-supplemental'),
  path.join(workspace, 'work', 'cs-verified-launchfix'),
];
const snapshotName = 'verified-snapshot.json';
const blocked =
  /\.(?:exe|dll|com|bat|cmd|ps1|psm1|psd1|vbs|vbe|js|jse|cjs|mjs|amxx|amx|lnk|asi|so|dylib|node|scr|pif|msi|msp|mst|msc|sys|drv|ocx|cpl|hta|wsf|wsh|jar|class|py|pyc|pyo|sh|bash|zsh|command|desktop|app|reg|inf)$/i;
const forbiddenComponent = /[<>:"|?*\x00-\x1f\x7f]/;
const windowsDevice = /^(?:con|prn|aux|nul|com[1-9]|lpt[1-9])(?:\.|$)/i;
const sha1 = data => crypto.createHash('sha1').update(data).digest('hex');
const fold = value => value.toLowerCase();
const unique = values => [...new Set(values)];

function inside(root, target) {
  const relative = path.relative(root, target);
  return (
    relative === '' ||
    (!path.isAbsolute(relative) && relative !== '..' && !relative.startsWith('..' + path.sep))
  );
}

function confined(root, target) {
  if (!inside(root, target)) throw new Error('Path escapes allowed directory: ' + target);
  return target;
}

function normalizeName(value) {
  if (typeof value !== 'string' || !value || value !== value.trim()) throw new Error('Invalid asset name');
  const name = value.replaceAll('\\', '/');
  if (path.posix.isAbsolute(name) || path.win32.isAbsolute(name))
    throw new Error('Absolute asset name: ' + name);
  const parts = name.split('/');
  if (parts.length < 2 || !/^(?:cstrike|valve)$/i.test(parts[0]))
    throw new Error('Only cstrike/ and valve/ assets are accepted: ' + name);
  for (const part of parts) {
    if (
      !part ||
      part === '.' ||
      part === '..' ||
      forbiddenComponent.test(part) ||
      /[. ]$/.test(part) ||
      windowsDevice.test(part)
    ) {
      throw new Error('Unsafe path component in ' + name);
    }
  }
  parts[0] = parts[0].toLowerCase();
  const result = parts.join('/');
  if (blocked.test(result)) throw new Error('Executable or code asset is forbidden: ' + result);
  return result;
}

function noLinks(root, target, allowMissing = false) {
  confined(root, target);
  const relative = path.relative(root, target);
  const names = relative ? relative.split(path.sep) : [];
  let current = root;
  for (const component of ['', ...names]) {
    if (component) current = path.join(current, component);
    let stat;
    try {
      stat = fs.lstatSync(current);
    } catch (error) {
      if (allowMissing && error.code === 'ENOENT') return;
      throw error;
    }
    if (stat.isSymbolicLink()) throw new Error('Symlink or junction is not accepted: ' + current);
    if (current !== target && !stat.isDirectory()) throw new Error('Expected directory: ' + current);
  }
  const realRoot = fs.realpathSync(root);
  const realTarget = fs.realpathSync(target);
  confined(realRoot, realTarget);
}

function regularSource(root, file) {
  noLinks(workspace, root);
  noLinks(root, file);
  const stat = fs.statSync(file);
  if (!stat.isFile()) throw new Error('Expected regular source file: ' + file);
  return stat;
}

function rejectExecutable(data, name) {
  const magic = data.length >= 4 ? data.readUInt32BE(0) : 0;
  if (
    (data.length >= 2 && data[0] === 0x4d && data[1] === 0x5a) ||
    magic === 0x7f454c46 ||
    [0xfeedface, 0xcefaedfe, 0xfeedfacf, 0xcffaedfe, 0xcafebabe, 0xbebafeca].includes(magic)
  ) {
    throw new Error('Executable binary signature in ' + name);
  }
}

function ensureOutputDirectory(directory) {
  confined(outputRoot, directory);
  noLinks(workspace, directory, true);
  fs.mkdirSync(directory, { recursive: true });
  noLinks(workspace, directory);
  if (!fs.statSync(directory).isDirectory()) throw new Error('Expected output directory: ' + directory);
}

function writeBuffer(file, data) {
  confined(outputRoot, file);
  ensureOutputDirectory(path.dirname(file));
  noLinks(outputRoot, file, true);
  if (fs.existsSync(file) && fs.readFileSync(file).equals(data)) return;
  const temporary = confined(
    outputRoot,
    path.join(
      path.dirname(file),
      '.merge-' + process.pid + '-' + crypto.randomBytes(8).toString('hex') + '.tmp'
    )
  );
  let descriptor;
  try {
    descriptor = fs.openSync(temporary, 'wx');
    fs.writeFileSync(descriptor, data);
    if (path.basename(file) === snapshotName) fs.fsyncSync(descriptor);
    fs.closeSync(descriptor);
    descriptor = undefined;
    fs.renameSync(temporary, file);
  } finally {
    if (descriptor !== undefined) fs.closeSync(descriptor);
    if (fs.existsSync(temporary)) fs.unlinkSync(temporary);
  }
}

function sourceSummary(input) {
  return {
    snapshot: input.snapshotPath,
    createdAt: input.snapshot.createdAt || null,
    selectedCount: input.selectedCount,
    verifiedCount: input.entries.length,
    completeSelection: input.complete,
    guarantee: input.snapshot.guarantee || null,
    signatureAuthentication: input.snapshot.signatureAuthentication || null,
  };
}

function loadInput(root) {
  const snapshotPath = path.join(root, snapshotName);
  regularSource(root, snapshotPath);
  const snapshot = JSON.parse(fs.readFileSync(snapshotPath, 'utf8'));
  if (!Array.isArray(snapshot.files) || !snapshot.files.length)
    throw new Error('Empty or invalid files list: ' + snapshotPath);
  if (!Array.isArray(snapshot.manifests) || !snapshot.manifests.length)
    throw new Error('Missing manifest provenance: ' + snapshotPath);
  if (
    !Number.isSafeInteger(snapshot.selectedCount) ||
    snapshot.selectedCount < snapshot.files.length ||
    snapshot.verifiedCount !== snapshot.files.length
  ) {
    throw new Error('Inconsistent snapshot counts; wait for source export to finish: ' + snapshotPath);
  }
  const seen = new Set();
  const entries = snapshot.files.map(entry => {
    const name = normalizeName(entry.name);
    const key = fold(name);
    if (seen.has(key)) throw new Error('Duplicate asset inside one input snapshot: ' + name);
    seen.add(key);
    if (
      !Number.isSafeInteger(entry.expectedSize) ||
      entry.expectedSize < 0 ||
      !/^[a-f0-9]{40}$/i.test(entry.expectedSha1 || '')
    ) {
      throw new Error('Missing or invalid expected size/SHA-1: ' + name);
    }
    if (entry.status && entry.status !== 'verified')
      throw new Error('Source entry was not verified: ' + name);
    if (
      !Number.isSafeInteger(Number(entry.depot)) ||
      Number(entry.depot) <= 0 ||
      !/^\d+$/.test(String(entry.manifestGid || ''))
    ) {
      throw new Error('Missing depot/manifest identity: ' + name);
    }
    const file = confined(root, path.join(root, ...name.split('/')));
    if (entry.file !== undefined) {
      if (typeof entry.file !== 'string' || !entry.file)
        throw new Error('Invalid snapshot file path: ' + name);
      const declaredFile = confined(root, path.resolve(root, entry.file));
      if (fold(declaredFile) !== fold(file))
        throw new Error('Snapshot file path does not match its confined asset name: ' + name);
    }
    return {
      name,
      key,
      file,
      expectedSize: entry.expectedSize,
      expectedSha1: entry.expectedSha1.toLowerCase(),
      depot: Number(entry.depot),
      manifestGid: String(entry.manifestGid),
      entry,
    };
  });
  const complete =
    snapshot.selectedCount === entries.length &&
    snapshot.completeSelection !== false &&
    snapshot.completeCstrike !== false;
  return { root, snapshotPath, snapshot, entries, selectedCount: snapshot.selectedCount, complete };
}

function combineManifests(inputs) {
  const byIdentity = new Map();
  for (const input of inputs)
    for (const manifest of input.snapshot.manifests) {
      const depot = Number(manifest.depot);
      const gid = String(manifest.gid ?? manifest.manifestGid ?? '');
      if (!Number.isSafeInteger(depot) || depot <= 0 || !/^\d+$/.test(gid))
        throw new Error('Invalid manifest identity in ' + input.snapshotPath);
      const key = depot + ':' + gid;
      const previous = byIdentity.get(key);
      if (previous) {
        if (previous.sha256 && manifest.sha256 && fold(previous.sha256) !== fold(manifest.sha256))
          throw new Error('Conflicting manifest SHA-256: ' + key);
        if (!previous.sha256 && manifest.sha256) previous.sha256 = manifest.sha256;
        previous.sourceSnapshots = unique([...previous.sourceSnapshots, input.snapshotPath]);
        previous.manifestPaths = unique([...previous.manifestPaths, manifest.manifestPath].filter(Boolean));
      } else {
        const { entries, ...metadata } = manifest;
        byIdentity.set(key, {
          ...metadata,
          depot,
          gid,
          sourceSnapshots: [input.snapshotPath],
          manifestPaths: manifest.manifestPath ? [manifest.manifestPath] : [],
        });
      }
    }
  return [...byIdentity.values()].sort((a, b) => a.depot - b.depot || a.gid.localeCompare(b.gid));
}

function assertNoUnexpectedOutputFiles(expectedNames) {
  noLinks(workspace, outputRoot, true);
  if (!fs.existsSync(outputRoot)) return;
  function scan(directory) {
    for (const entry of fs.readdirSync(directory, { withFileTypes: true })) {
      const file = confined(outputRoot, path.join(directory, entry.name));
      noLinks(outputRoot, file);
      if (entry.isDirectory()) scan(file);
      else if (entry.isFile()) {
        const name = path.relative(outputRoot, file).replaceAll('\\', '/');
        if (name !== snapshotName && !expectedNames.has(fold(name)))
          throw new Error(
            'Unexpected old file in combined output; refusing to publish an incomplete inventory: ' + name
          );
      } else throw new Error('Unsupported output filesystem entry: ' + file);
    }
  }
  scan(outputRoot);
}

function main() {
  if (process.argv.length > 2)
    throw new Error('No arguments are accepted; all input/output paths are fixed relative to this package.');
  const inputs = sourceRoots.map(loadInput);
  const manifests = combineManifests(inputs);
  const manifestKeys = new Set(manifests.map(m => m.depot + ':' + m.gid));
  const grouped = new Map();
  for (const input of inputs)
    for (const entry of input.entries) {
      if (!manifestKeys.has(entry.depot + ':' + entry.manifestGid))
        throw new Error('Entry has no matching manifest provenance: ' + entry.name);
      const previous = grouped.get(entry.key);
      if (
        previous &&
        (previous.expectedSize !== entry.expectedSize || previous.expectedSha1 !== entry.expectedSha1)
      ) {
        throw new Error('Conflicting duplicate asset size/SHA-1: ' + entry.name);
      }
      if (previous) previous.sources.push({ input, entry });
      else grouped.set(entry.key, { ...entry, sources: [{ input, entry }] });
    }
  // 同一路径不能一边是文件，一边又当目录用，写文件前先查清楚。
  for (const key of grouped.keys()) {
    const components = key.split('/');
    for (let i = 1; i < components.length; i++)
      if (grouped.has(components.slice(0, i).join('/')))
        throw new Error('Asset file/directory path conflict: ' + key);
  }
  assertNoUnexpectedOutputFiles(new Set(grouped.keys()));
  ensureOutputDirectory(outputRoot);
  const files = [];
  for (const group of [...grouped.values()].sort((a, b) => a.name.localeCompare(b.name))) {
    const target = confined(outputRoot, path.join(outputRoot, ...group.name.split('/')));
    const provenance = [];
    for (let index = 0; index < group.sources.length; index++) {
      const { input, entry } = group.sources[index];
      regularSource(input.root, entry.file);
      const data = fs.readFileSync(entry.file);
      const actualHash = sha1(data);
      if (data.length !== entry.expectedSize || actualHash !== entry.expectedSha1)
        throw new Error('Source buffer size/SHA-1 mismatch: ' + entry.file);
      rejectExecutable(data, entry.name);
      // 就写刚才核过的那份 Buffer，重新打开路径可能已经是另一个文件了。
      if (index === 0) writeBuffer(target, data);
      provenance.push({
        snapshot: input.snapshotPath,
        file: entry.file,
        originalSource: entry.entry.source || entry.entry.sourceUrl || null,
        depot: entry.depot,
        manifestGid: entry.manifestGid,
        expectedSize: entry.expectedSize,
        expectedSha1: entry.expectedSha1,
      });
    }
    const written = fs.readFileSync(target);
    if (written.length !== group.expectedSize || sha1(written) !== group.expectedSha1)
      throw new Error('Post-write verification failed: ' + target);
    files.push({
      name: group.name,
      file: target,
      expectedSize: group.expectedSize,
      expectedSha1: group.expectedSha1,
      computedSize: written.length,
      computedSha1: group.expectedSha1,
      depot: group.depot,
      manifestGid: group.manifestGid,
      depots: unique(provenance.map(x => x.depot)),
      manifestGids: unique(provenance.map(x => x.manifestGid)),
      sources: provenance,
      status: 'verified',
    });
  }
  // 没验过的条目不知道有没有重名，按最多可能有几份计数，合并结果仍标成不完整。
  const missingSelectionCount = inputs.reduce(
    (sum, input) => sum + input.selectedCount - input.entries.length,
    0
  );
  const snapshot = {
    createdAt: new Date().toISOString(),
    exportDir: outputRoot,
    guarantee:
      'Every listed asset is the same Buffer checked by size and SHA-1 against an input verified snapshot, then written and rehashed. Every duplicate source Buffer was independently checked. Source snapshots refer to cached Steam manifests; Valve manifest signatures were not independently authenticated. No claim of a complete retail game is made.',
    signatureAuthentication: 'NOT_INDEPENDENTLY_VERIFIED; inherited cached-manifest provenance only',
    manifests,
    selectedCount: files.length + missingSelectionCount,
    verifiedCount: files.length,
    completeSelection: inputs.every(input => input.complete),
    selectedCountIsUpperBound: missingSelectionCount > 0,
    duplicateCount: inputs.reduce((sum, input) => sum + input.entries.length, 0) - files.length,
    sources: inputs.map(sourceSummary),
    files,
  };
  assertNoUnexpectedOutputFiles(new Set(grouped.keys()));
  // 文件和哈希都验完才发清单。中途哪怕只错一份，也要报错退出，别接着导入。
  writeBuffer(
    path.join(outputRoot, snapshotName),
    Buffer.from(JSON.stringify(snapshot, null, 2) + '\n', 'utf8')
  );
  console.log(
    JSON.stringify(
      {
        output: outputRoot,
        selectedCount: snapshot.selectedCount,
        verifiedCount: snapshot.verifiedCount,
        duplicates: snapshot.duplicateCount,
        manifests: manifests.length,
        completeSelection: snapshot.completeSelection,
      },
      null,
      2
    )
  );
}

try {
  main();
} catch (error) {
  console.error('Verified asset merge failed: ' + error.message);
  process.exitCode = 1;
}
