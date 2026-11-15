#!/usr/bin/env python3
"""Writes the genre presets (with amp models from ~/Music/Amp Models) into the AmpStack preset folder
and keeps a copy in plugins/ampstack/presets. Re-running overwrites them.

--levels FILE takes "name: level dB" lines (from the "genre preset" test) and sets each preset's output
gain so they all land near the same loudness."""
import os, pathlib, re, sys
from xml.sax.saxutils import quoteattr

DEFAULTS = {
    "in_gain": 0, "out_gain": 0,
    "gate_on": 1, "gate_threshold": -60, "gate_release": 60,
    "comp_on": 0, "comp_threshold": -24, "comp_ratio": 4, "comp_attack": 8, "comp_release": 120, "comp_makeup": 6,
    "pitch_on": 0, "pitch_mode": 0, "oct_down": 0.7, "oct_up": 0, "oct_dry": 1, "shift_semitones": -2, "shift_mix": 1,
    "amp_on": 1, "amp_input": 0, "amp_output": 0, "amp_normalise": 1,
    "cab_on": 0, "cab_level": 0,
    "eq_on": 1, "eq_lowcut": 70, "eq_low": 0, "eq_mid1": 0, "eq_mid1_freq": 450, "eq_mid2": 0, "eq_mid2_freq": 2000,
    "eq_high": 0, "eq_highcut": 12000,
    "dbl_on": 0, "dbl_mix": 0.7, "dbl_width": 1, "dbl_spread": 16, "dbl_humanize": 0.5,
    "bass_on": 0, "bass_level": -6, "bass_tone": 400, "bass_drive": 0.3, "guitar_level": 0,
}

lib = pathlib.Path.home() / "Music" / "Amp Models"
def jcm(ch): return lib / "Marshall JCM800 2203 - 4x12 Marshall" / f"JCM800 2203_4x12 Marshall_{ch}_SM57.nam"
def evh(ch, ts9=False): return lib / "EVH 5150III 6L6 50W + Mesa Rectifier 4x12 V30" / f"EVH 5150III 6L6 50W {ch}{' + TS9' if ts9 else ''} + Mesa Rectifier 4x12 V30.nam"
def twin(ch): return lib / "Fender '65 Twin Reverb Reissue - 2x12 Combo" / f"Fender 65' Twin Reverb_2x12_{ch}_SM57.nam"

tight_double = dict(dbl_on=1, dbl_mix=1.0, dbl_width=1, dbl_spread=12, dbl_humanize=0.3)

PRESETS = {
    "Pop Punk - Green Day Crunch": (jcm("HOT"), dict(
        gate_threshold=-55, gate_release=45, eq_lowcut=90, eq_low=1, eq_mid1=-2, eq_mid1_freq=400,
        eq_mid2=1.5, eq_mid2_freq=2200, eq_highcut=9500, **tight_double)),
    "Pop Punk - Modern Wall": (evh("Blue", ts9=True), dict(
        gate_threshold=-52, gate_release=35, eq_lowcut=100, eq_low=1.5, eq_mid1=-3, eq_mid1_freq=500,
        eq_mid2=1, eq_mid2_freq=2500, eq_highcut=9000, **tight_double)),
    "Alternative - Grunge": (jcm("HI GAIN"), dict(
        gate_threshold=-55, eq_lowcut=80, eq_low=2, eq_mid1=-3.5, eq_mid1_freq=600, eq_mid2=0.5, eq_mid2_freq=1800,
        eq_highcut=8000, dbl_on=1, dbl_mix=0.8, dbl_spread=18, dbl_humanize=0.6)),
    "Alternative - Big Riff": (evh("Red", ts9=True), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=90, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1400,
        eq_highcut=8500, **tight_double)),
    "Blues - Warm Clean": (twin("WARM"), dict(
        gate_threshold=-72, comp_on=1, comp_threshold=-28, comp_ratio=2.5, comp_attack=15, comp_release=180,
        comp_makeup=4, amp_input=3, eq_low=-1, eq_mid1=1.5, eq_mid1_freq=700, eq_highcut=7500)),
    "Blues - Edge of Breakup": (jcm("EDGE"), dict(
        gate_threshold=-68, amp_input=-3, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=800, eq_high=-1, eq_highcut=8000)),
    "Crunch - Classic Rock": (jcm("CRUNCH"), dict(
        gate_threshold=-62, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=650, eq_mid2=1, eq_mid2_freq=2000, eq_highcut=9000,
        dbl_on=1, dbl_mix=0.5, dbl_spread=20)),
    "Brit Pop - Jangle Crunch": (jcm("CLEAN"), dict(
        gate_threshold=-65, amp_input=6, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=10, comp_makeup=4,
        eq_lowcut=100, eq_low=-2, eq_mid2=3, eq_mid2_freq=2500, eq_high=2, eq_highcut=11000,
        dbl_on=1, dbl_mix=0.6, dbl_width=0.8, dbl_spread=22)),
    "Indie - Jangly Clean": (twin("BRIGHT"), dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-30, comp_ratio=4, comp_attack=3, comp_release=150, comp_makeup=7,
        eq_lowcut=110, eq_low=-1.5, eq_high=2, eq_highcut=12000, dbl_on=1, dbl_mix=0.5, dbl_spread=24, dbl_humanize=0.6)),
    "Indie - Garage Crunch": (jcm("EDGE"), dict(
        gate_threshold=-62, amp_input=4, eq_lowcut=120, eq_low=-1, eq_mid2=3, eq_mid2_freq=1600, eq_highcut=8000,
        dbl_on=1, dbl_mix=0.7, dbl_spread=14)),
    # Rough starting points in the style of known tones, built from the gear on disk.
    "Style - Gojira-ish Tight Metal": (evh("Red", ts9=True), dict(
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_low=1, eq_mid1=-1.5, eq_mid1_freq=400,
        eq_mid2=2, eq_mid2_freq=1200, eq_highcut=8000, **tight_double)),
    "Style - Mayer-ish Clean": (twin("CLEAN"), dict(
        gate_threshold=-75, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=12, comp_release=200,
        comp_makeup=5, amp_input=2, eq_lowcut=80, eq_low=1, eq_mid1=1, eq_mid1_freq=350, eq_high=-1.5, eq_highcut=7000)),
    "Style - Blink-ish Pop Punk": (jcm("HI GAIN"), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=95, eq_low=1.5, eq_mid1=-4, eq_mid1_freq=500,
        eq_mid2=1, eq_mid2_freq=2500, eq_highcut=9000, **tight_double)),
    # Pairs for real double tracking: record the part twice, pan one take left and one right.
    # Different amps and complementary mids keep the two sides apart; the doubler stays off.
    "Pair - Pop Punk L": (jcm("HOT"), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=90, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1000,
        eq_highcut=9000)),
    "Pair - Pop Punk R": (evh("Blue", ts9=True), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=100, eq_mid1=-2.5, eq_mid1_freq=500, eq_mid2=2, eq_mid2_freq=2200,
        eq_highcut=9500)),
    "Pair - Alternative L": (jcm("HI GAIN"), dict(
        gate_threshold=-55, eq_lowcut=85, eq_low=1, eq_mid1=-3, eq_mid1_freq=550, eq_mid2=1.5, eq_mid2_freq=900,
        eq_highcut=8000)),
    "Pair - Alternative R": (evh("Red", ts9=True), dict(
        gate_threshold=-55, eq_lowcut=95, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1800, eq_highcut=8500)),
    "Pair - Metal L": (evh("Red", ts9=True), dict(
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_mid1=-1.5, eq_mid1_freq=400, eq_mid2=2, eq_mid2_freq=1100,
        eq_highcut=8000)),
    "Pair - Metal R": (evh("Blue", ts9=True), dict(
        gate_threshold=-50, gate_release=25, eq_lowcut=105, eq_mid1=-2, eq_mid1_freq=500, eq_mid2=2, eq_mid2_freq=1700,
        eq_highcut=8500)),
    "Pair - Crunch L": (jcm("CRUNCH"), dict(
        gate_threshold=-62, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=650, eq_highcut=9000)),
    "Pair - Crunch R": (jcm("EDGE"), dict(
        gate_threshold=-62, amp_input=3, eq_lowcut=90, eq_mid2=2, eq_mid2_freq=1600, eq_highcut=9500)),
    "Pair - Indie Jangle L": (twin("BRIGHT"), dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-30, comp_ratio=4, comp_attack=3, comp_makeup=7,
        eq_lowcut=110, eq_mid2=1.5, eq_mid2_freq=1200, eq_high=2, eq_highcut=12000)),
    "Pair - Indie Jangle R": (jcm("CLEAN"), dict(
        gate_threshold=-68, amp_input=5, comp_on=1, comp_threshold=-28, comp_ratio=3, comp_attack=5, comp_makeup=5,
        eq_lowcut=110, eq_low=-1.5, eq_mid2=2.5, eq_mid2_freq=2600, eq_high=1.5, eq_highcut=11000)),
    "Lead - Singing Marshall": (jcm("LEAD"), dict(
        gate_threshold=-60, comp_on=1, comp_threshold=-22, comp_ratio=3, comp_attack=20, comp_makeup=3,
        eq_lowcut=90, eq_mid1=2, eq_mid1_freq=800, eq_highcut=8500)),
}

out_dirs = [pathlib.Path(os.environ.get("XDG_DATA_HOME", pathlib.Path.home() / ".local/share")) / "DieslAudio/AmpStack/Presets",
            pathlib.Path(__file__).resolve().parent.parent / "plugins/ampstack/presets"]

levels = {}
if "--levels" in sys.argv:
    for line in open(sys.argv[sys.argv.index("--levels") + 1]):
        m = re.match(r"\s*(.+): (-?[\d.]+) dB", line)
        if m:
            levels[m.group(1)] = float(m.group(2))
target = -14.0

for name, (model, overrides) in PRESETS.items():
    if name in levels:
        overrides = {**overrides, "out_gain": round(max(-12.0, min(12.0, target - levels[name])), 1)}
    if not model.exists():
        raise SystemExit(f"missing model for {name}: {model}")
    values = {**DEFAULTS, **overrides}
    unknown = set(overrides) - set(DEFAULTS)
    if unknown:
        raise SystemExit(f"{name}: unknown parameters {unknown}")
    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "",
             f'<AmpStack model={quoteattr(str(model))} impulse="">']
    lines += [f'  <PARAM id="{k}" value="{float(v)}"/>' for k, v in sorted(values.items())]
    lines.append("</AmpStack>\n")
    for d in out_dirs:
        d.mkdir(parents=True, exist_ok=True)
        (d / f"{name}.ampstack").write_text("\n".join(lines))
    print("wrote", name, "->", model.name)
