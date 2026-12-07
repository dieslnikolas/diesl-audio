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
    "pitch_on": 0, "pitch_mode": 1, "oct_down": 0.7, "oct_up": 0, "oct_dry": 1, "shift_semitones": -12, "shift_mix": 0.5,
    "pitch_tone": 20000,
    "pedal_on": 0, "pedal_input": 0, "pedal_output": 0,
    "dly_on": 0, "dly_time": 380, "dly_sync": 1, "dly_division": 5, "dly_feedback": 0.3, "dly_mix": 0.25,
    "dly_tone": 4000, "dly_pingpong": 0,
    "rev_on": 0, "rev_mode": 0, "rev_size": 0.4, "rev_decay": 1.5, "rev_predelay": 15, "rev_tone": 6000, "rev_mix": 0.2, "rev_lowcut": 150, "rev_highcut": 9000,
    "amp_on": 1, "amp_input": 0, "amp_output": 0, "amp_normalise": 1,
    "cab_on": 0, "cab_level": 0,
    "eq_on": 1, "eq_lowcut": 70, "eq_low": 0, "eq_mid1": 0, "eq_mid1_freq": 450, "eq_mid2": 0, "eq_mid2_freq": 2000,
    "eq_high": 0, "eq_highcut": 12000, "eq_steep": 0,
    "dbl_on": 0, "dbl_mix": 0.7, "dbl_width": 1, "dbl_spread": 16, "dbl_humanize": 0.5,
    "bass_on": 0, "bass_level": -6, "bass_tone": 400, "bass_drive": 0.3, "guitar_level": 0,
}

# The factory presets are built on the free sound kit (see src/SoundKit.h and docs/sound-kit.md): amp-head
# captures without a cabinet, a drive pedal and cabinet IRs, all referenced inside the library as
# "@<folder>|<keyword in the file name>". The captures are gain ladders, so a preset picks its gain by the file.
AC30 = "@Amps/Vox AC30|"
DELUXE = "@Amps/Fender Deluxe Reverb|"
PLEXI = "@Amps/Marshall 1959 Plexi|"
JCM = "@Amps/Marshall JCM800 2203|"
ORANGE = "@Amps/Orange Rockerverb MK3|"
PEAVEY = "@Amps/Peavey 6505+|"
# Drive 0: the clean boost that tightens a high-gain amp.
TS9 = "@Pedals/Ibanez TS9|drive 0 tone 7"
BASSMAN = "@Cabs/Fender Bassman 2x12|sm57 - cap edge"
GREENBACK = "@Cabs/Marshall 4x12 Greenback|sm57 1.75in"
V30 = "@Cabs/Mesa OS 4x12 V30|mesa_os_4x12"
# Optional rows: the Dumble ODS #102 Ford (83 captures, "SLAMMIN_DUMBLE_FORD_OD_FORD_S") and the AC30's own
# Alnico Blue 2x12 ("VOX AC30 BLUE 1" and "2", mix ready).
DUMBLE = "@Amps/Dumble ODS 102 Ford|"
ALNICO = "@Cabs/Vox AC30 Alnico Blue 2x12|blue 1"
# Guitar bodies for the acoustic sim, written by AmpStack itself (src/dsp/AcousticBody.h).
DREADNOUGHT = "@Cabs/Diesl Acoustic Body|dreadnought body"
PARLOR = "@Cabs/Diesl Acoustic Body|parlor body"
# The acoustic simulator capture (sound kit, optional download).
AC3 = "@Amps/Acoustic Sim Zoom AC-3 (full rig)|"
# Full rigs (#34, optional downloads): amp, cab and mic in one capture, so the Cab stays off.
SUPER_REVERB = "@Amps/Fender Super Reverb 1965 (full rig)|bfsr"
JCM_RIG = "@Amps/Marshall JCM800 V30 (full rig)|jcm800"
RIG_5150 = "@Amps/Peavey 5150 Mesa 4x12 (full rig)|maxon mesa os sm57"

def deluxe(step):
    # Fender Deluxe Reverb 1965 through the Bassman's Jensens: CLEANEST, CLEAN, EDGY, HOT, ... ("CLEAN - Fender ...").
    return (DELUXE + f"{step.lower()} - fender", BASSMAN, {})

def ac30(step, cab=GREENBACK):
    # AC30S1 pack: "pedal clean", "historic chime", "edge of breakup", "hair clip", ...
    return (AC30 + step, cab, {})

def plexi(setting):
    # Marshall 1959BJA: "low 2" ... "low 10", "high 2" ... "high 10", "super bowl" (Billie Joe's settings).
    return (PLEXI + setting, GREENBACK, {})

def jcm(gain):
    # JCM800 2203 at master 6, gain 1-10 ("... MV6 G7 - AZG").
    return (JCM + f"mv6 g{gain} -", GREENBACK, {})

def dumble(setting):
    # Dumble ODS #102 Ford: "cln_main_s", "od_ford_s", "od_carlton_s", ... (_S standard, _XS the lighter models).
    return (DUMBLE + setting, BASSMAN, {})

def orange(channel):
    # Rockerverb MK3: "clean", "crunch g5", "rock g6", "higain g7", through the V30 4x12 like an Orange PPC412.
    return (ORANGE + channel, V30, {})

def peavey(gain, voice="midforward"):
    # 6505+ lead channel, "midforward" or "scooped", gain 1-10 ("APP-6505Plus-MidForward-Gain-07").
    return (PEAVEY + f"{voice}-gain-{gain:02d}", V30, {})

ts9 = dict(pedal=TS9, pedal_on=1)

room = dict(rev_on=1, rev_size=0.3, rev_decay=0.8, rev_predelay=10, rev_tone=5000, rev_mix=0.15)
hall = dict(rev_on=1, rev_size=0.7, rev_decay=2.4, rev_predelay=30, rev_tone=6000, rev_mix=0.25)
slap = dict(dly_on=1, dly_sync=0, dly_time=110, dly_feedback=0.1, dly_mix=0.18, dly_tone=3000)
dotted = dict(dly_on=1, dly_sync=1, dly_division=1, dly_feedback=0.35, dly_mix=0.22, dly_tone=4000, dly_pingpong=1)
tight_double = dict(dbl_on=1, dbl_mix=1.0, dbl_width=1, dbl_spread=12, dbl_humanize=0.3)

# Real space reverb (the OpenAIR spaces of the sound kit, optional downloads): "space" is not a parameter,
# it becomes the preset's space reference. Size 50 % and Decay at the top play the space as measured.
MINSTER = "@Spaces/York Minster|minster1_000_ortf_48k"
STAIRWAY = "@Spaces/Stairway York|stairwell_ortf"
def real_space(space, **values):
    return dict(rev_on=1, rev_mode=1, rev_size=0.5, rev_decay=10, space=space, **values)

PRESETS = {
    "Pop Punk - Green Day Crunch": (plexi("super bowl"), dict(
        gate_threshold=-55, gate_release=45, eq_lowcut=90, eq_low=1, eq_mid1=-2, eq_mid1_freq=400,
        eq_mid2=1.5, eq_mid2_freq=2200, eq_highcut=9500, **tight_double)),
    "Pop Punk - Modern Wall": (peavey(5), dict(**ts9,
        gate_threshold=-52, gate_release=35, eq_lowcut=100, eq_low=1.5, eq_mid1=-3, eq_mid1_freq=500,
        eq_mid2=1, eq_mid2_freq=2500, eq_highcut=9000, **tight_double)),
    "Pop Punk - Orange Crunch": (orange("crunch g5"), dict(
        gate_threshold=-56, gate_release=40, eq_lowcut=95, eq_low=1, eq_mid1=-1.5, eq_mid1_freq=500,
        eq_mid2=2, eq_mid2_freq=1800, eq_highcut=9500, **tight_double)),
    "Pop Punk - Orange Wall": (orange("higain g7"), dict(
        gate_threshold=-52, gate_release=35, eq_lowcut=100, eq_low=1.5, eq_mid1=-2.5, eq_mid1_freq=450,
        eq_mid2=1.5, eq_mid2_freq=2200, eq_highcut=9000, **tight_double)),
    "Alternative - Grunge": (jcm(8), dict(
        gate_threshold=-55, eq_lowcut=80, eq_low=2, eq_mid1=-3.5, eq_mid1_freq=600, eq_mid2=0.5, eq_mid2_freq=1800,
        eq_highcut=8000, dbl_on=1, dbl_mix=0.8, dbl_spread=18, dbl_humanize=0.6)),
    "Alternative - Big Riff": (peavey(4), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=90, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1400,
        eq_highcut=8500, **tight_double)),
    "Blues - Warm Clean": (deluxe("CLEAN"), dict(
        gate_threshold=-72, comp_on=1, comp_threshold=-28, comp_ratio=2.5, comp_attack=15, comp_release=180,
        comp_makeup=4, eq_low=-1, eq_mid1=1.5, eq_mid1_freq=700, eq_highcut=7500, **room, **slap)),
    "Blues - Edge of Breakup": (deluxe("EDGY"), dict(
        gate_threshold=-68, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=800, eq_high=-1, eq_highcut=8000, **room)),
    "Crunch - Classic Rock": (plexi("high 6"), dict(
        gate_threshold=-62, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=650, eq_mid2=1, eq_mid2_freq=2000, eq_highcut=9000,
        dbl_on=1, dbl_mix=0.5, dbl_spread=20, **room)),
    "Brit Pop - Jangle Crunch": (ac30("historic chime"), dict(
        gate_threshold=-65, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=10, comp_makeup=4,
        eq_lowcut=100, eq_low=-2, eq_mid2=3, eq_mid2_freq=2500, eq_high=2, eq_highcut=11000,
        dbl_on=1, dbl_mix=0.6, dbl_width=0.8, dbl_spread=22, **hall)),
    "Indie - Jangly Clean": (ac30("pedal clean", BASSMAN), dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-30, comp_ratio=4, comp_attack=3, comp_release=150, comp_makeup=7,
        eq_lowcut=110, eq_low=-1.5, eq_high=2, eq_highcut=12000, dbl_on=1, dbl_mix=0.5, dbl_spread=24, dbl_humanize=0.6, **hall, **dotted)),
    "Indie - Garage Crunch": (plexi("low 8"), dict(
        gate_threshold=-62, eq_lowcut=120, eq_low=-1, eq_mid2=3, eq_mid2_freq=1600, eq_highcut=8000,
        dbl_on=1, dbl_mix=0.7, dbl_spread=14, **room)),
    # Rough starting points in the style of known tones, built from the gear on disk.
    "Metal - Gojira-ish Tight": (peavey(7), dict(**ts9,
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_low=1, eq_mid1=-1.5, eq_mid1_freq=400,
        eq_mid2=2, eq_mid2_freq=1200, eq_highcut=8000, **tight_double)),
    "Blues - Mayer-ish Clean": (deluxe("CLEANEST"), dict(
        gate_threshold=-75, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=12, comp_release=200,
        comp_makeup=5, eq_lowcut=80, eq_low=1, eq_mid1=1, eq_mid1_freq=350, eq_high=-1.5, eq_highcut=7000, **hall, **slap)),
    "Pop Punk - Blink-ish": (jcm(9), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=95, eq_low=1.5, eq_mid1=-4, eq_mid1_freq=500,
        eq_mid2=1, eq_mid2_freq=2500, eq_highcut=9000, **tight_double)),
    # Pairs for real double tracking: record the part twice, pan one take left and one right.
    # Different amps and complementary mids keep the two sides apart; the doubler stays off. Lows and highs
    # match between L and R (within about 3 dB per band on the test DI), or the image leans to one side.
    "Pair - Pop Punk L": (jcm(7), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=90, eq_low=1.5, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1000,
        eq_highcut=9000)),
    "Pair - Pop Punk R": (orange("higain g7"), dict(
        gate_threshold=-55, gate_release=40, eq_lowcut=130, eq_low=-3, eq_mid1=-5, eq_mid1_freq=280, eq_mid2=2, eq_mid2_freq=2200,
        eq_highcut=9500)),
    "Pair - Alternative L": (jcm(9), dict(
        gate_threshold=-55, eq_lowcut=85, eq_low=2.5, eq_mid1=-3, eq_mid1_freq=550, eq_mid2=1.5, eq_mid2_freq=900,
        eq_highcut=8000)),
    "Pair - Alternative R": (peavey(4), dict(
        gate_threshold=-55, eq_lowcut=120, eq_low=-3.5, eq_mid1=-2, eq_mid1_freq=450, eq_mid2=2, eq_mid2_freq=1800, eq_highcut=8500)),
    "Pair - Metal L": (peavey(7), dict(**ts9,
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_mid1=-1.5, eq_mid1_freq=400, eq_mid2=2, eq_mid2_freq=1100,
        eq_highcut=8000)),
    "Pair - Metal R": (peavey(7, "scooped"), dict(**ts9,
        gate_threshold=-50, gate_release=25, eq_lowcut=105, eq_mid1=-2, eq_mid1_freq=500, eq_mid2=2, eq_mid2_freq=1700,
        eq_highcut=8500)),
    "Pair - Crunch L": (plexi("high 6"), dict(
        gate_threshold=-62, eq_lowcut=80, eq_mid1=2, eq_mid1_freq=650, eq_highcut=9000)),
    "Pair - Crunch R": (jcm(4), dict(
        gate_threshold=-62, eq_lowcut=90, eq_mid2=2, eq_mid2_freq=1600, eq_highcut=9500)),
    "Pair - Indie Jangle L": (ac30("pedal clean", BASSMAN), dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-30, comp_ratio=4, comp_attack=3, comp_makeup=7,
        eq_lowcut=110, eq_mid2=1.5, eq_mid2_freq=1200, eq_high=2, eq_highcut=12000)),
    "Pair - Indie Jangle R": (ac30("historic chime"), dict(
        gate_threshold=-68, amp_input=-1, comp_on=1, comp_threshold=-28, comp_ratio=3, comp_attack=5, comp_makeup=5,
        eq_lowcut=110, eq_low=-1.5, eq_mid2=2.5, eq_mid2_freq=2600, eq_highcut=9000)),
    # Acoustic and bass: no amp, dynamics and EQ only (the template's FX sends add the space).
    "Acoustic - Natural": (None, dict(
        amp_on=0, gate_threshold=-75, comp_on=1, comp_threshold=-24, comp_ratio=3, comp_attack=12, comp_release=150,
        comp_makeup=5, eq_lowcut=85, eq_low=-1, eq_mid1=-3, eq_mid1_freq=250, eq_mid2=1.5, eq_mid2_freq=3500,
        eq_high=2.5, eq_highcut=16000, dbl_on=1, dbl_mix=0.35, dbl_width=0.7, dbl_spread=20, dbl_humanize=0.4)),
    # Acoustic sim: an electric guitar made acoustic. The real thing is a capture of an acoustic simulator pedal
    # (Zoom AC-3 into a Boss Acoustic Singer, miked: amp and speaker inside, so no Cab); the EQ only trims the lows
    # a little and adds air, a fast compressor gives the pick attack, the doubler some width. (The synthetic guitar
    # body IRs of the first try sounded like nothing, 2026-11-25; only the 12-string variant keeps them.)
    "Acoustic - Sim AC-3": (AC3, dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=5, comp_release=120,
        comp_makeup=4, eq_lowcut=80, eq_low=-1, eq_high=2, eq_highcut=18000,
        dbl_on=1, dbl_mix=0.3, dbl_width=0.7, dbl_spread=16, dbl_humanize=0.4)),
    "Acoustic - Sim AC-3 Strummed": (AC3, dict(
        gate_threshold=-70, comp_on=1, comp_threshold=-28, comp_ratio=4, comp_attack=10, comp_release=150,
        comp_makeup=5, eq_lowcut=100, eq_low=-2, eq_mid1=-2, eq_mid1_freq=300, eq_high=3, eq_highcut=18000,
        dbl_on=1, dbl_mix=0.5, dbl_width=1, dbl_spread=20, dbl_humanize=0.5)),
    "Acoustic - Sim AC-3 12-string": (AC3, dict(
        gate_threshold=-70, pitch_on=1, shift_semitones=12, shift_mix=0.35, comp_on=1, comp_threshold=-26,
        comp_ratio=3, comp_attack=5, comp_release=120, comp_makeup=4, eq_lowcut=90, eq_high=3, eq_highcut=18000,
        dbl_on=1, dbl_mix=0.4, dbl_width=0.9, dbl_spread=20, dbl_humanize=0.5)),
    "Acoustic - Sim 12-string": ((None, DREADNOUGHT, {}), dict(
        amp_on=0, cab_level=12, gate_threshold=-70, pitch_on=1, shift_semitones=12, shift_mix=0.35, comp_on=1, comp_threshold=-28,
        comp_ratio=4, comp_attack=3, comp_release=120, comp_makeup=5, eq_lowcut=100, eq_low=-2, eq_mid1=-4,
        eq_mid1_freq=550, eq_mid2=3, eq_mid2_freq=5000, eq_high=6, eq_highcut=18000,
        dbl_on=1, dbl_mix=0.4, dbl_width=0.9, dbl_spread=20, dbl_humanize=0.5)),
    "Bass - DI": (None, dict(
        amp_on=0, gate_threshold=-68, comp_on=1, comp_threshold=-22, comp_ratio=4, comp_attack=10, comp_release=120,
        comp_makeup=6, eq_lowcut=35, eq_low=2, eq_mid1=-2, eq_mid1_freq=250, eq_mid2=1.5, eq_mid2_freq=900, eq_highcut=8000)),
    "Bass - From Guitar": (None, dict(
        amp_on=0, gate_threshold=-62, gate_release=40, pitch_on=1, shift_semitones=-12, shift_mix=1, pitch_tone=500,
        comp_on=1, comp_threshold=-20, comp_ratio=3, comp_attack=10, comp_makeup=3,
        eq_lowcut=30, eq_highcut=8000)),
    "Ambient - Cathedral Clean": (deluxe("CLEANEST"), dict(
        gate_threshold=-75, comp_on=1, comp_threshold=-28, comp_ratio=3, comp_attack=15, comp_release=200, comp_makeup=4,
        eq_lowcut=100, eq_low=-1, eq_high=1, eq_highcut=10000, dbl_on=1, dbl_mix=0.4, dbl_width=0.8, dbl_spread=20,
        **dotted, **real_space(MINSTER, rev_predelay=40, rev_tone=4500, rev_lowcut=300, rev_highcut=8000, rev_mix=0.35))),
    "Indie - Stairwell Jangle": (ac30("historic chime"), dict(
        gate_threshold=-68, amp_input=-2, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=8, comp_makeup=4,
        eq_lowcut=110, eq_low=-1.5, eq_mid2=2, eq_mid2_freq=2500, eq_highcut=10000,
        **real_space(STAIRWAY, rev_predelay=10, rev_tone=7000, rev_lowcut=250, rev_highcut=10000, rev_mix=0.2))),
    # Ready to play on a full rig: the capture brings its own cabinet and mic, the chain only trims around it.
    # The Super Reverb capture sits at the edge of breakup; 4 dB less into it plays clean and breaks up when dug in.
    "Blues - Full Rig Super Reverb": (SUPER_REVERB, dict(
        gate_threshold=-72, amp_input=-4, comp_on=1, comp_threshold=-28, comp_ratio=2.5, comp_attack=15, comp_release=180,
        comp_makeup=3, eq_lowcut=80, eq_mid1=1, eq_mid1_freq=700, eq_high=-1, eq_highcut=9000, **room)),
    # The JCM800 capture is set low (gain 2): 6 dB more into it is the classic punk crunch.
    "Pop Punk - Full Rig JCM800": (JCM_RIG, dict(
        gate_threshold=-56, gate_release=40, amp_input=6, eq_lowcut=95, eq_low=1, eq_mid1=-2, eq_mid1_freq=450,
        eq_mid2=1, eq_mid2_freq=2200, eq_highcut=9500, **tight_double)),
    # 5150 with a Maxon OD808 in front, already tight and EQ'd for palm muting.
    "Metal - Full Rig 5150": (RIG_5150, dict(
        gate_threshold=-50, gate_release=25, eq_lowcut=100, eq_mid1=-1, eq_mid1_freq=400, eq_mid2=1, eq_mid2_freq=1500,
        eq_highcut=8500, **tight_double)),
    # The two optional rows, one preset each.
    "Blues - Dumble Overdrive": (dumble("od_ford_s"), dict(
        gate_threshold=-65, comp_on=1, comp_threshold=-24, comp_ratio=2.5, comp_attack=20, comp_release=180,
        comp_makeup=3, eq_lowcut=85, eq_mid1=1, eq_mid1_freq=750, eq_high=-1, eq_highcut=7500, **room, **slap)),
    "Brit Pop - Alnico Chime": (ac30("historic chime", ALNICO), dict(
        gate_threshold=-66, comp_on=1, comp_threshold=-26, comp_ratio=3, comp_attack=10, comp_makeup=4,
        eq_lowcut=100, eq_low=-1.5, eq_mid2=2, eq_mid2_freq=2500, eq_high=1.5, eq_highcut=11000,
        dbl_on=1, dbl_mix=0.6, dbl_width=0.8, dbl_spread=22, **room)),
    "Lead - Singing Marshall": (plexi("high 10"), dict(
        gate_threshold=-60, comp_on=1, comp_threshold=-22, comp_ratio=3, comp_attack=20, comp_makeup=3,
        eq_lowcut=90, eq_mid1=2, eq_mid1_freq=800, eq_highcut=8500, **hall, **dotted)),
}

# The AmpStack library: Music/AmpStack on every system. Factory presets go into one folder per genre
# ("Pop Punk/Pop Punk - Blink-ish"); pairs and general chains into Special.
library = pathlib.Path(os.environ.get("AMPSTACK_HOME", pathlib.Path.home() / "Music" / "AmpStack"))
factory_dirs = [library / "Presets" / "Factory", pathlib.Path(__file__).resolve().parent.parent / "plugins/ampstack/presets"]

def targets(name):
    group = name.split(" - ")[0]
    folder = "Special" if group in ("Pair", "General") else group
    return [d / folder for d in factory_dirs]

# Output gains as they are now, for --relative (read before the clean-up below deletes the files).
current_gain = {}
for d in factory_dirs:
    for f in d.rglob("*.ampstack") if d.exists() else []:
        text = f.read_text()
        gains = [float(v) for v in re.findall(r'id="(?:out_gain|amp_output)" value="(-?[\d.]+)"', text)]
        current_gain.setdefault(f.stem, sum(gains))

# Start clean: everything this script wrote before (any layout), but not the plugin's General presets.
generated_names = set(PRESETS) | {"Style - Gojira-ish Tight Metal", "Style - Mayer-ish Clean", "Style - Blink-ish Pop Punk",
                                  "Nikous - Rhythm L (blues crunch)", "Nikous - Rhythm R (blues crunch)", "Nikous - Bass (DI)",
                                  "Nikous - Rhythm L", "Nikous - Rhythm R", "Nikous - Lead clean", "Nikous - High gain",
                                  "Nikous - Acoustic", "Nikous - Bass", "Nikous - Bass from guitar",
                                  "Acoustic - Sim Dreadnought", "Acoustic - Sim Parlor"}
for d in factory_dirs:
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
        # --relative: the presets were measured with their current output gain, so correct it; otherwise
        # they were measured at 0 dB. A second relative pass settles presets that hit the limiter.
        base = current_gain.get(name, 0.0) if "--relative" in sys.argv else 0.0
        gain = round(max(-30.0, min(30.0, base + target - levels[name])), 1)
        # The output knob stops at +12 dB; what is left goes onto the amp's output (quiet clean captures).
        out = min(gain, 12.0)
        overrides = {**overrides, "out_gain": out}
        if gain > out and model:
            overrides["amp_output"] = round(gain - out, 1)
    impulse = ""
    space = overrides.get("space", "")
    pedal = overrides.get("pedal", "")
    overrides = {k: v for k, v in overrides.items() if k not in ("space", "pedal")}
    if isinstance(model, tuple):
        model, impulse, rig = model
        # the preset's own amp_input adds to the channel's gain offset
        rig = dict(rig)
        if "amp_input" in overrides and "amp_input" in rig:
            rig["amp_input"] += overrides["amp_input"]
        overrides = {**overrides, **rig, "cab_on": 1}
    values = {**DEFAULTS, **overrides}
    unknown = set(overrides) - set(DEFAULTS)
    if unknown:
        raise SystemExit(f"{name}: unknown parameters {unknown}")
    lines = ['<?xml version="1.0" encoding="UTF-8"?>', "",
             f'<AmpStack model={quoteattr(model or "")}' + (f' pedal={quoteattr(pedal)}' if pedal else "")
             + f' impulse={quoteattr(impulse)}' + (f' space={quoteattr(space)}' if space else "") + ">"]
    lines += [f'  <PARAM id="{k}" value="{float(v)}"/>' for k, v in sorted(values.items())]
    lines.append("</AmpStack>\n")
    for d in targets(name):
        d.mkdir(parents=True, exist_ok=True)
        (d / f"{name}.ampstack").write_text("\n".join(lines))
    print("wrote", name, "->", model or "(no amp)", pedal, impulse)
