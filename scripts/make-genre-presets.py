#!/usr/bin/env python3
"""Writes the genre presets (with amp models from ~/Music/AmpStack/Amps) into the AmpStack preset folder
and keeps a copy in plugins/ampstack/presets. Re-running overwrites them.

--levels FILE takes "name: level dB" lines (from the "genre preset" test) and sets each preset's output
gain so they all land near the same loudness."""
import os, pathlib, re, sys
from xml.sax.saxutils import quoteattr

DEFAULTS = {
    "in_gain": 0, "out_gain": 0, "lim_on": 1, "lim_ceiling": -1,
    "gate_on": 1, "gate_threshold": -60, "gate_release": 60, "gate_attack": 0.8,
    "comp_on": 0, "comp_threshold": -24, "comp_ratio": 4, "comp_attack": 8, "comp_release": 120, "comp_makeup": 6,
    "pitch_on": 0, "pitch_mode": 0, "oct_down": 0.7, "oct_up": 0, "oct_dry": 1, "shift_semitones": -2, "shift_mix": 1,
    "pedal_on": 0, "pedal_input": 0, "pedal_output": 0,
    "dly_on": 0, "dly_time": 380, "dly_sync": 0, "dly_division": 1, "dly_feedback": 0.3, "dly_mix": 0.25,
    "dly_tone": 4000, "dly_pingpong": 0,
    "rev_on": 0, "rev_size": 0.4, "rev_decay": 1.5, "rev_predelay": 15, "rev_tone": 6000, "rev_mix": 0.2,
    "amp_on": 1, "amp_input": 0, "amp_output": 0, "amp_normalise": 1,
    "cab_on": 0, "cab_level": 0,
    "eq_on": 1, "eq_lowcut": 70, "eq_low": 0, "eq_mid1": 0, "eq_mid1_freq": 450, "eq_mid2": 0, "eq_mid2_freq": 2000,
    "eq_high": 0, "eq_highcut": 12000,
    "dbl_on": 0, "dbl_mix": 0.7, "dbl_width": 1, "dbl_spread": 16, "dbl_humanize": 0.5,
    "bass_on": 0, "bass_level": -6, "bass_tone": 400, "bass_drive": 0.3, "guitar_level": 0,
}

lib = pathlib.Path(os.environ.get("AMPSTACK_HOME", pathlib.Path.home() / "Music" / "AmpStack")) / "Amps"
def jcm(ch): return lib / "Marshall JCM800 2203 - 4x12 Marshall" / f"JCM800 2203_4x12 Marshall_{ch}_SM57.nam"
def evh(ch, ts9=False): return lib / "EVH 5150III 6L6 50W + Mesa Rectifier 4x12 V30" / f"EVH 5150III 6L6 50W {ch}{' + TS9' if ts9 else ''} + Mesa Rectifier 4x12 V30.nam"
def twin(ch): return lib / "Fender '65 Twin Reverb Reissue - 2x12 Combo" / f"Fender 65' Twin Reverb_2x12_{ch}_SM57.nam"

room = dict(rev_on=1, rev_size=0.3, rev_decay=0.8, rev_predelay=10, rev_tone=5000, rev_mix=0.15)
hall = dict(rev_on=1, rev_size=0.7, rev_decay=2.4, rev_predelay=30, rev_tone=6000, rev_mix=0.25)
slap = dict(dly_on=1, dly_sync=0, dly_time=110, dly_feedback=0.1, dly_mix=0.18, dly_tone=3000)
dotted = dict(dly_on=1, dly_sync=1, dly_division=1, dly_feedback=0.35, dly_mix=0.22, dly_tone=4000, dly_pingpong=1)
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
        comp_makeup=4, amp_input=3, eq_low=-1, eq_mid1=1.5, eq_mid1_freq=700, eq_highcut=7500, **room, **slap)),
    "Blues - Edge of Breakup": (jcm("EDGE"), dict(
        gate_threshold=-68, amp_input=-3, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=800, eq_high=-1, eq_highcut=8000, **room)),
    "Crunch - Classic Rock": (jcm("CRUNCH"), dict(
        gate_threshold=-62, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=650, eq_mid2=1, eq_mid2_freq=2000, eq_highcut=9000,
        dbl_on=1, dbl_mix=0.5, dbl_spread=20, **room)),
    "Brit Pop - Jangle Crunch": (jcm("CLEAN"), dict(
        gate_threshold=-65, amp_input=6, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=10, comp_makeup=4,
        eq_lowcut=100, eq_low=-2, eq_mid2=3, eq_mid2_freq=2500, eq_high=2, eq_highcut=11000,
        dbl_on=1, dbl_mix=0.6, dbl_width=0.8, dbl_spread=22, **hall)),
    "Indie - Jangly Clean": (twin("BRIGHT"), dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-30, comp_ratio=4, comp_attack=3, comp_release=150, comp_makeup=7,
        eq_lowcut=110, eq_low=-1.5, eq_high=2, eq_highcut=12000, dbl_on=1, dbl_mix=0.5, dbl_spread=24, dbl_humanize=0.6, **hall, **dotted)),
    "Indie - Garage Crunch": (jcm("EDGE"), dict(
        gate_threshold=-62, amp_input=4, eq_lowcut=120, eq_low=-1, eq_mid2=3, eq_mid2_freq=1600, eq_highcut=8000,
        dbl_on=1, dbl_mix=0.7, dbl_spread=14, **room)),
    # Rough starting points in the style of known tones, built from the gear on disk.
    "Metal - Gojira-ish Tight": (evh("Red", ts9=True), dict(
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_low=1, eq_mid1=-1.5, eq_mid1_freq=400,
        eq_mid2=2, eq_mid2_freq=1200, eq_highcut=8000, **tight_double)),
    "Blues - Mayer-ish Clean": (twin("CLEAN"), dict(
        gate_threshold=-75, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=12, comp_release=200,
        comp_makeup=5, amp_input=2, eq_lowcut=80, eq_low=1, eq_mid1=1, eq_mid1_freq=350, eq_high=-1.5, eq_highcut=7000, **hall, **slap)),
    "Pop Punk - Blink-ish": (jcm("HI GAIN"), dict(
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
    # Presets for the Nikous Mix template in rig (Reaper): sends to the FX returns provide the space,
    # so these stay dry; L/R tracks are panned by the template.
    "Nikous - Rhythm L": (jcm("CRUNCH"), dict(
        gate_threshold=-64, amp_input=-2, eq_lowcut=90, eq_low=-0.5, eq_mid1=2, eq_mid1_freq=700, eq_mid2=0.5,
        eq_mid2_freq=1800, eq_highcut=9000)),
    "Nikous - Rhythm R": (jcm("EDGE"), dict(
        gate_threshold=-64, amp_input=2, eq_lowcut=95, eq_mid1=1, eq_mid1_freq=500, eq_mid2=2, eq_mid2_freq=1500,
        eq_highcut=9500)),
    "Nikous - Lead clean": (twin("BRIGHT"), dict(
        gate_threshold=-72, comp_on=1, comp_threshold=-30, comp_ratio=5, comp_attack=5, comp_release=150, comp_makeup=8,
        amp_input=-4, eq_lowcut=90, eq_mid1=-2, eq_mid1_freq=250, eq_mid2=3, eq_mid2_freq=2500, eq_high=3, eq_highcut=12000,
        rev_on=1, rev_size=0.2, rev_decay=0.6, rev_predelay=4, rev_tone=9000, rev_mix=0.12)),
    "Nikous - High gain": (evh("Red", ts9=True), dict(
        gate_threshold=-50, gate_release=30, eq_lowcut=100, eq_mid1=-2.5, eq_mid1_freq=400, eq_mid2=-1, eq_mid2_freq=3500,
        eq_highcut=9000, comp_on=1, comp_threshold=-14, comp_ratio=2, comp_attack=20, comp_makeup=1)),
    "Nikous - Acoustic": (None, dict(
        amp_on=0, gate_threshold=-75, comp_on=1, comp_threshold=-24, comp_ratio=3, comp_attack=12, comp_release=150,
        comp_makeup=5, eq_lowcut=85, eq_low=-1, eq_mid1=-3, eq_mid1_freq=250, eq_mid2=1.5, eq_mid2_freq=3500,
        eq_high=2.5, eq_highcut=16000, dbl_on=1, dbl_mix=0.35, dbl_width=0.7, dbl_spread=20, dbl_humanize=0.4)),
    "Nikous - Bass": (None, dict(
        amp_on=0, gate_threshold=-68, comp_on=1, comp_threshold=-22, comp_ratio=4, comp_attack=10, comp_release=120,
        comp_makeup=6, eq_lowcut=35, eq_low=2, eq_mid1=-2, eq_mid1_freq=250, eq_mid2=1.5, eq_mid2_freq=900, eq_highcut=8000)),
    "Nikous - Bass from guitar": (None, dict(
        amp_on=0, gate_threshold=-62, gate_release=40, bass_on=1, bass_level=0, bass_tone=500, bass_drive=0.35,
        guitar_level=-60, comp_on=1, comp_threshold=-20, comp_ratio=3, comp_attack=10, comp_makeup=3,
        eq_lowcut=30, eq_highcut=8000)),
    "Lead - Singing Marshall": (jcm("LEAD"), dict(
        gate_threshold=-60, comp_on=1, comp_threshold=-22, comp_ratio=3, comp_attack=20, comp_makeup=3,
        eq_lowcut=90, eq_mid1=2, eq_mid1_freq=800, eq_highcut=8500, **hall, **dotted)),
}

# The AmpStack library: Music/AmpStack on every system. Factory presets go into one folder per genre
# ("Pop Punk/Pop Punk - Blink-ish"); pairs and general chains into Special. The Nikous presets are the
# user's own: they go into User/Nikous and never into the repo.
library = pathlib.Path(os.environ.get("AMPSTACK_HOME", pathlib.Path.home() / "Music" / "AmpStack"))
factory_dirs = [library / "Presets" / "Factory", pathlib.Path(__file__).resolve().parent.parent / "plugins/ampstack/presets"]
own_dir = library / "Presets" / "User" / "Nikous"

def targets(name):
    group = name.split(" - ")[0]
    if group == "Nikous":
        return [own_dir]
    folder = "Special" if group in ("Pair", "General") else group
    return [d / folder for d in factory_dirs]

# Start clean: everything this script wrote before (any layout), but not the plugin's General presets.
generated_names = set(PRESETS) | {"Style - Gojira-ish Tight Metal", "Style - Mayer-ish Clean", "Style - Blink-ish Pop Punk",
                                  "Nikous - Rhythm L (blues crunch)", "Nikous - Rhythm R (blues crunch)", "Nikous - Bass (DI)"}
for d in factory_dirs + [own_dir]:
    if d.exists():
        for f in d.rglob("*.ampstack"):
            if f.stem in generated_names:
                f.unlink()
        for sub in sorted(d.rglob("*"), reverse=True):
            if sub.is_dir() and not any(sub.iterdir()):
                sub.rmdir()

levels = {}
if "--levels" in sys.argv:
    for line in open(sys.argv[sys.argv.index("--levels") + 1]):
        m = re.match(r"\s*(.+): (-?[\d.]+) dB", line.split("  (peak")[0])
        if m:
            levels[m.group(1)] = float(m.group(2))
target = -18.0  # loudness of a -20 dB RMS guitar take after the preset (test: guitarDI)

for name, (model, overrides) in PRESETS.items():
    if name in levels:
        overrides = {**overrides, "out_gain": round(max(-12.0, min(12.0, target - levels[name])), 1)}
    if model is not None and not model.exists():
        raise SystemExit(f"missing model for {name}: {model}")
    values = {**DEFAULTS, **overrides}
    unknown = set(overrides) - set(DEFAULTS)
    if unknown:
        raise SystemExit(f"{name}: unknown parameters {unknown}")
    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "",
             f'<AmpStack model={quoteattr(str(model) if model else "")} impulse="">']
    lines += [f'  <PARAM id="{k}" value="{float(v)}"/>' for k, v in sorted(values.items())]
    lines.append("</AmpStack>\n")
    for d in targets(name):
        d.mkdir(parents=True, exist_ok=True)
        (d / f"{name}.ampstack").write_text("\n".join(lines))
    print("wrote", name, "->", model.name if model else "(no amp)")
