// 按 Baldi's Basics Classic 1.4.3 原目录找图，直接保留 PNG 的像素和透明通道。
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const root = path.resolve(__dirname, '../../../../outputs/baldi-original-port/extracted');
const dest = path.join(__dirname, 'assets');
fs.mkdirSync(dest, { recursive: true });
const textures = {
  warning: 'Sprite/sharedassets0.assets/5_WarningScreen.png',
  mode_back: 'Texture2D/sharedassets1.assets/82_Back.png',
  mode_back_selected: 'Texture2D/sharedassets1.assets/22_Back_Selected.png',
  title: 'Texture2D/sharedassets1.assets/44_title_final.png',
  background: 'Texture2D/sharedassets1.assets/9_Background.png',
  start: 'Sprite/sharedassets1.assets/187_Start.png',
  start_selected: 'Sprite/sharedassets1.assets/219_Start_Selected.png',
  story: 'Texture2D/sharedassets1.assets/31_Story.png',
  story_selected: 'Texture2D/sharedassets1.assets/79_Story_Selected.png',
  endless: 'Texture2D/sharedassets1.assets/18_Endless.png',
  endless_selected: 'Texture2D/sharedassets1.assets/19_Endless_Selected.png',
  how: 'Sprite/sharedassets1.assets/154_How.png',
  how_selected: 'Sprite/sharedassets1.assets/202_How_Selected.png',
  options: 'Sprite/sharedassets1.assets/242_Options.png',
  options_selected: 'Sprite/sharedassets1.assets/204_Options_Selected.png',
  credits: 'Sprite/sharedassets1.assets/155_Credits.png',
  credits_selected: 'Sprite/sharedassets1.assets/147_Credits_Selected.png',
  exit: 'Sprite/sharedassets1.assets/225_Exit.png',
  exit_selected: 'Sprite/sharedassets1.assets/196_Exit_Selected.png',
  back: 'Sprite/sharedassets1.assets/209_Back.png',
  back_selected: 'Sprite/sharedassets1.assets/152_Back_Selected.png',
  story_icon: 'Sprite/sharedassets1.assets/208_StoryIcon.png',
  endless_icon: 'Sprite/sharedassets1.assets/181_EndlessIcon.png',
  item_slots: 'Sprite/sharedassets1.assets/185_ItemSlots.png',
  cursor: 'Sprite/sharedassets1.assets/227_CursorSprite_1.png',
};
const spinDir = 'Sprite/sharedassets1.assets';
const frames = fs.readdirSync(path.join(root, spinDir));
// HeadSpin 的文件名前面还有资源编号，按尾巴的四位帧号取，别让巴迪倒着转。
for (let i = 0; i < 48; i++) {
  const frame = String(i).padStart(4, '0');
  const name = frames.find(f => f.endsWith('_HeadSpin' + frame + '.png'));
  if (!name) throw Error('Missing original spin frame ' + frame);
  textures['spin' + frame] = spinDir + '/' + name;
}

const manifest = [];
for (const [name, relativePath] of Object.entries(textures)) {
  const src = path.join(root, relativePath);
  const out = path.join(dest, name + '.png');
  const bytes = fs.readFileSync(src);
  if (bytes.subarray(0, 8).toString('hex') !== '89504e470d0a1a0a') throw new Error('not PNG: ' + src);
  fs.writeFileSync(out, bytes);
  manifest.push({
    name,
    source: relativePath,
    width: bytes.readUInt32BE(16),
    height: bytes.readUInt32BE(20),
    sha256: crypto.createHash('sha256').update(bytes).digest('hex'),
  });
}

fs.writeFileSync(
  path.join(dest, 'manifest.json'),
  JSON.stringify(
    {
      origin: 'Official Baldi’s Basics Classic v1.4.3 game assets; private local compatibility port',
      textures: manifest,
    },
    null,
    2
  ) + '\n'
);
console.log('Copied', manifest.length, 'original UI PNGs');
for (const { name, width, height } of manifest) console.log(name, width + 'x' + height);
