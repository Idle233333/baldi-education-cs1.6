// 倒地只取原精灵第一帧，调色板、锚点和像素一字节都别改。
// SPR_ORIENTED 让它沿地板躺平。继续朝着镜头转的话，绕半圈会以为它又站起来了。
const fs = require('node:fs');
const path = require('node:path');
const base = path.resolve(__dirname, '..', 'mod/cstrike/sprites/baldi_original');
const downDir = path.join(base, 'down');
const SPR_ORIENTED = 3;
const SPR_CULL_NONE = 1;
const FRAME_HEADER_BYTES = 20;

function floorPose(actor, file) {
  // IDSP v2 的 40 字节文件头后面依次是颜色数、RGB 表和第一帧。
  const colors = actor.readUInt16LE(40);
  const frameOffset = 42 + 3 * colors;
  const width = actor.readInt32LE(frameOffset + 12);
  const height = actor.readInt32LE(frameOffset + 16);
  const frameEnd = frameOffset + FRAME_HEADER_BYTES + width * height;
  if (
    actor.toString('ascii', 0, 4) !== 'IDSP' ||
    actor.readInt32LE(4) !== 2 ||
    actor.readInt32LE(frameOffset) !== 0 ||
    width <= 0 ||
    height <= 0 ||
    frameEnd > actor.length
  )
    throw Error('Expected original GoldSrc sprite with a single first frame: ' + file);

  const pose = Buffer.from(actor.subarray(0, frameEnd));
  pose.writeInt32LE(SPR_ORIENTED, 8);
  pose.writeInt32LE(1, 28);
  pose.writeInt32LE(SPR_CULL_NONE, 32); // 从上面看也别剔除。
  return pose;
}

fs.mkdirSync(downDir, { recursive: true });
for (const name of ['baldi', 'principal', 'playtime', 'sweep', 'prize_angles', 'bully', 'crafters']) {
  const file = name + '.spr';
  const actor = fs.readFileSync(path.join(base, file));
  fs.writeFileSync(path.join(downDir, file), floorPose(actor, file));
}
