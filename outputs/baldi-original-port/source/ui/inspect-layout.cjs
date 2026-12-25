// 只读反编译出的 Unity 场景 YAML。先按 fileID 找组件，再查 RectTransform。
// 核对菜单位置时把锚点和轴心一块看，光抄像素坐标，换个宽屏又跑偏。
const fs = require('fs');
const path = require('path');
const root = path.resolve(__dirname, '../../../../work/baldi-classic-143-decomp/BALDI/Assets/Scene/Scenes');
for (const scene of ['MainMenu.unity', 'School.unity']) {
  const data = fs.readFileSync(path.join(root, scene), 'utf8');
  const documents = new Map();
  for (const part of data.split(/(?=^--- !u!)/m)) {
    const id = /^--- !u!\d+ &(\d+)/.exec(part);
    if (id) documents.set(id[1], part);
  }
  const names = scene.startsWith('Main')
    ? /TitleImage|Start Button|Story Mode|Endless Mode|StoryButton|EndlessButton|How To Play|Options|Credits|Exit|Back|Canvas/i
    : /ItemSlots|ItemSelect|ItemSlot|NotebookCount|Stamina|MathGame|ThinkPad|PauseMenu|GameOver|ExitCount|Canvas/i;
  console.log('\n' + scene);
  for (const doc of documents.values()) {
    const name = /^  m_Name: ([^\r\n]*)/m.exec(doc);
    if (!name || !names.test(name[1])) continue;
    const goid = /^--- !u!1 &(\d+)/.exec(doc)?.[1];
    if (!goid) continue;
    const componentIds = [...doc.matchAll(/^  - component: \{fileID: (\d+)\}/gm)].map(x => x[1]);
    const rect = componentIds.map(x => documents.get(x)).find(x => x && /^RectTransform:/m.test(x));
    if (!rect) continue;
    const rectValue = key => new RegExp('^  ' + key + ': ([^\\r\\n]*)', 'm').exec(rect)?.[1];
    console.log(
      JSON.stringify({
        name: name[1],
        goid,
        anchorMin: rectValue('m_AnchorMin'),
        anchorMax: rectValue('m_AnchorMax'),
        position: rectValue('m_AnchoredPosition'),
        size: rectValue('m_SizeDelta'),
        pivot: rectValue('m_Pivot'),
      })
    );
  }
}
