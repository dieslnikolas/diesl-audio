# Diesl Audio UI standard

Every Diesl window (AmpStack, VoxStack, BassStack and every single-module plugin) follows the same frame and the
same rules, so a user who knows one plugin knows them all. The shared pieces live in `shared/ui/` (`Chrome.h`,
`GainControl.h`, `LookAndFeel.h`, `Widgets.h`); a plugin uses them rather than drawing its own.

## The frame

```
+---------------------------------------------------------------------------------------------+
| BRAND  name      [actions: presets, sound kit, group, low latency, tuner]  CPU  IN  OUT  [=] |  header
+---------------------------------------------------------------------------------------------+
|  (stacks only: the block strip)                                                              |
|  +---------------------------------------------------------------------------------------+  |
|  | | Block name                                            < preset >  [save]   (power)  |  |  panel
|  |   one-line description                                                                |  |
|  |                                                                                       |  |
|  |   sections ...                                                                        |  |
|  +---------------------------------------------------------------------------------------+  |
+---------------------------------------------------------------------------------------------+
| help for the control under the mouse                       48 kHz   Plugin 0.2.0   diesl.cz |  footer
+---------------------------------------------------------------------------------------------+
```

### Header (left to right)

1. **Brand mark** with the plugin's short name (`paintBrand`).
2. **Actions**: preset navigation (stacks), Sound kit button (when the plugin plays downloads), Diesl Mix group,
   Low latency (bolt, when the plugin supports it), Tuner (fork, stacks).
3. **CPU / RAM / LAT** readout (`UsageReadout`): three short lines, right-aligned.
4. **IN** gain with its meter (`GainControl`, `io_in`). Instruments have no IN.
5. **OUT** gain with its meter (`GainControl`, `io_out`; the stacks add the LIMIT pill).
6. **Main menu** (hamburger), always the last thing on the right.

IN / OUT are the plugin's own trim (-24..+24 dB, smoothed), after the module's parameters so old states keep their
order. With the plugin switched off they are skipped too: off is a bit-exact pass-through.

### Main menu

The plugin's own items first (Sound kit, presets folder, group, settings), then a separator and the shared tail from
`chrome::addCommonItems` / `chrome::linksMenu`, handled by `chrome::handleCommon`:

- **Links**: the plugin's page on diesl.cz, all Diesl plugins, the changelog, GitHub, report a problem.
- **Open the Diesl Audio library folder**.
- **About <plugin> <version>**.

Ids 9000 and up belong to the shared part; a plugin's own ids stay below.

### Footer (`FooterBar`, 26 px)

- Left: the tooltip of whatever is under the mouse, at once and in full (the tooltip window still shows it later).
  Every control therefore needs a tooltip; parameters take theirs from the module's `getHelp`.
- Right: sample rate, plugin name and version (`dieslVersion`, the CMake project version), diesl.cz. Clicking it opens
  the plugin's page.

## The page

- One panel per block: colour tab, name, one-line description, the block preset bar and the power button on the right.
- Content is grouped into **sections** (a titled, rounded box with the block colour as a tab). A section holds, top to
  bottom: an optional picture (what the settings do: a waveform, a curve, the step pattern), lines of menus and
  switches, then one row of knobs.
- Sections in one row share their picture height and number of lines, so the knob rows line up across the row.
- **No empty boxes.** A section with two knobs does not sit next to a tall picture row; move it to a row of its peers.
  Weights follow the number of knobs, so knobs keep about the same spacing everywhere.
- Prefer more rows over squeezing; a window may grow taller, the minimum width is 1000 px.
- Show, don't only label: anything with a pattern or a curve gets a picture, and where it makes sense the picture is
  also the editor (the Synth's arp steps are clicked straight in the grid, the EQ's points are dragged).
- Colours: `palette` for chrome, the block's colour for its own controls; green pill = on, red pill = off.
- Every knob: double-click resets it, its value text sits under the label.

## Checking

Every UI change is checked with screenshots: `AMPSTACK_SCREENSHOT=<dir>` with the test binary writes a PNG of every
window. Look at them before committing; the ones in `docs/screenshots/` are refreshed from there.
