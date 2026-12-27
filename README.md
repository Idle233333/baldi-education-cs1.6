**此项目使用了AI辅助制作，仅供娱乐，轻喷🙏🙏🙏**

**This project was made with AI assistance, just for fun, please go easy on it🙏🙏🙏**

# Baldi’s Basics × CS 1.6

七本笔记，一把 AWP，校长还在管我跑步🤣🤣🤣

Seven notebooks, one AWP, and the principal still thinks running is the problem🤣🤣🤣
**仅含移植源码** · **Source only** · Windows x86 · Xash3D FWGS · AMX Mod X

这个非官方项目把《巴迪的基础教育》Classic 1.4.3 的答题、追逐和逃生流程接到 CS 1.6 上，移动、射击、换弹和买枪由 CS 处理

Collect all seven notebooks, deal with the faculty and find your way out — CS handles the gunplay, Pawn runs the school and the principal remains deeply committed to hallway etiquette

## 从哪看起 / Start here

| 想看什么 / Feature | 源码入口 / Entry point |
| --- | --- |
| 插件入口与状态 / Plugin and state | [baldi_original.sma](outputs/baldi-original-port/source/baldi_original.sma) |
| 课堂、答题与结局 / Quizzes and endings | [Flow](outputs/baldi-original-port/source/baldi_flow.inc) · [Finale](outputs/baldi-original-port/source/baldi_finale.inc) · [Bonus](outputs/baldi-original-port/source/baldi_bonus.inc) |
| 追逐、命中与装备 / Pursuit, hits and loadouts | [NPCs](outputs/baldi-original-port/source/baldi_npcs.inc) · [Combat](outputs/baldi-original-port/source/baldi_combat.inc) · [Gear](outputs/baldi-original-port/source/baldi_gear.inc) |
| 菜单与 HUD / Native UI | [Menu](outputs/baldi-original-port/source/ui/baldi_menu.c) · [HUD](outputs/baldi-original-port/source/ui/baldi_client_proxy.c) |
| 场景转换与地图工具 / Scene conversion and map viewer | [Converter](outputs/baldi-original-port/source/convert-scene.py) · [Viewer](outputs/baldi-original-port/source/map) · [Helpers](work) |
| 回归测试 / Regression checks | [Pawn](outputs/baldi-original-port/source/baldi_selftest.inc) · [Mock UI](outputs/baldi-original-port/source/ui/smoke) |

## 本地构建 / Local builds

仓库保留原工作区的相对路径，适用于已有资源和构建工具的开发环境，单独克隆后无法直接启动游戏或完成全量构建

Keep the folder layout intact — a fresh clone gives you the code, while a full build needs a prepared local workspace with your own game files, generated data and toolchain

| 位置 / Location | 需要准备 / Local inputs |
| --- | --- |
| `work/` | `baldi-original/BALDI_Data`, `original-map/`, `xash-source/xash3d-fwgs-master/engine/cdll_int.h` |
| `outputs/baldi-original-port/` | `tools/amxx/`, `tools/sdhlt/`, `extracted/`, `mod/cstrike/`, `runtime/cstrike/` |
| `outputs/baldi-original-port/source/` | `ui/upstream/`, `original-fonts/`, `scene-manifest.json`, local scene reference data |

Pawn 编译还需要下面五个本地生成的头文件，放在 `baldi_original.sma` 旁边

Keep these five locally generated includes next to `baldi_original.sma` before compiling the plugin

```text
baldi_bonus_scene.inc
baldi_door_scene.inc
baldi_flow_audio.inc
baldi_flow_scene.inc
baldi_npc_scene.inc
```

开发环境使用 Node.js、Python 3（UnityPy、Pillow、dnfile）、支持 32 位目标的 MinGW、AMX Mod X 1.10 和 SDHLT

The scripts look for `python`, `gcc`, `g++` and `objdump` on PATH — set `BALDI_PYTHON`, `BALDI_GCC`, `BALDI_CXX` or `BALDI_OBJDUMP` to override them

先在仓库根目录检查脚本语法，不需要游戏资源

Run these syntax checks from the repo root without game assets

```sh
node --check outputs/baldi-original-port/source/build-port.cjs
python -m compileall -q outputs/baldi-original-port/source work
```

准备好依赖后再运行构建命令，脚本会更新本地开发副本里的插件、地图和客户端文件

Run the build commands below in a prepared development copy — they write to the local mod and runtime folders

```sh
node outputs/baldi-original-port/source/build-port.cjs
node outputs/baldi-original-port/source/map/build-map.cjs
```

## 资源与许可 / Credits

原版游戏、音画素材、引擎二进制和反编译参考均未随仓库发布，详见[第三方说明](THIRD_PARTY.md)

Game files, original art and audio, engine binaries and decompiled references stay out of this repo — see [third-party credits](THIRD_PARTY.md)
