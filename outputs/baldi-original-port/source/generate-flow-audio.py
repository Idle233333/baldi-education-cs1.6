"""从 WAV 的采样数算台词时长，生成 Pawn 用的顺序表。"""

import wave
from pathlib import Path

BASE = Path(__file__).resolve().parents[1]
sounds = [
    ("HI", "bal_hi"),
    ("MATH_INTRO", "bal_math_intro"),
    ("HOWTO", "bal_general_howto"),
    *[("NUMBER%d" % i, "bal_math_%d" % i) for i in range(10)],
    ("PLUS", "bal_math_plus"),
    ("MINUS", "bal_math_minus"),
    ("TIMES", "bal_math_times"),
    ("DIVIDED", "bal_math_divided"),
    ("EQUALS", "bal_math_equals"),
    *[("PROBLEM%d" % i, "bal_general_problem%d" % i) for i in range(1, 4)],
    *[("PRAISE%d" % i, "bal_praise%d" % i) for i in range(1, 6)],
    ("PRIZE", "bal_getprize"),
    ("ALL", "bal_allnotebooks"),
    ("NEEDMORE", "bal_door"),
    ("SCHOOL", "mus_school"),
    ("LEARN", "mus_learn"),
    ("HANG", "mus_hang"),
    ("BUZZ", "buzz"),
    ("SCREECH", "bal_screech"),
    ("MACHINE_QUIET", "quiet_noise_loop"),
    ("MACHINE_START", "loudnoiseintroloop"),
    ("MACHINE_REV", "loud_noise_3"),
    ("MACHINE_LOOP", "loud_noise_3_loop"),
    ("WIN", "great"),
    ("LOSE", "ohno"),
    ("SECRET", "recording"),
    ("SWITCH", "mec_slingshot"),
]
# 别靠耳朵估秒数，巴迪最后那句还没说完就退游戏的坑，踩过一次就够了。
durations = []
for _, name in sounds:
    with wave.open(str(BASE / "mod/cstrike/sound/baldi_original/npc" / (name + ".wav")), "rb") as wav:
        durations.append(wav.getnframes() / wav.getframerate())
lines = [
    "// Generated from original AudioClip PCM samples; see media-conversion.json.",
    "enum { " + ", ".join("FA_" + key for key, _ in sounds) + ", FLOW_AUDIO_COUNT };",
    "new const g_flowSound[FLOW_AUDIO_COUNT][] = {",
    ",\n".join('    "baldi_original/npc/' + name + '.wav"' for _, name in sounds),
    "};",
    "new const Float:g_flowSoundLength[FLOW_AUDIO_COUNT] = {",
    ",\n".join("    %.6f" % v for v in durations),
    "};",
]
(BASE / "source/baldi_flow_audio.inc").write_text("\n".join(lines) + "\n", encoding="utf-8")
print("Original flow audio:", len(sounds))
