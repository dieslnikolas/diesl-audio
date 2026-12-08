-- @description Diesl: New synthwave song - tracks with Diesl Drums, Synth, Reverb and Tape, presets set, a 4-bar idea to play
-- @about
--   Pick a flavour (warm and nostalgic, or dark and hard). The script adds a folder of tracks to the current project:
--   Drums, Bass, Pad, Keys, Arp and Lead with Diesl Drums / Diesl Synth on their presets, a gated reverb return
--   fed from the drums, Diesl Tape on the folder, the tempo, and a 4-bar loop of MIDI (beat, bass, chords, arp
--   chords) so it plays at once. The Lead track is left empty for your melody. Everything is one undo step.

local FLAVOURS = {
  {
    name = "Warm and nostalgic (80s sunset)",
    folder = "Synthwave", bpm = 100,
    -- A minor: Am - F - C - G
    chords = { { 57, 60, 64 }, { 53, 57, 60 }, { 48, 52, 55 }, { 55, 59, 62 } },
    drums = "Midnight", bass = "Summer chorus bass", pad = "Cruising pad", keys = "Golden hour keys",
    arp = "Night drive arp", lead = "Nostalgia lead", tape = "Synthwave tape",
    hats = 8,
  },
  {
    name = "Dark and hard (darksynth, 80s action game)",
    folder = "Darksynth", bpm = 118,
    -- F minor: Fm - Db - Eb - C
    chords = { { 53, 56, 60 }, { 49, 53, 56 }, { 51, 55, 58 }, { 48, 52, 55 } },
    drums = "Darksynth", bass = "Darksynth bass", pad = "Dark city pad", keys = "Hallway stab",
    arp = "Darksynth arp", lead = "Neon blood lead", tape = "Horror VHS",
    hats = 16,
  },
}

local GATED_RETURN = "Gated return"

local function msg(text) reaper.ShowMessageBox(text, "Diesl: New synthwave song", 0) end

-- Adds a Diesl plugin and loads its preset by name; returns the FX index and whether the preset was found.
local function add_fx(track, plugin, preset)
  local fx = reaper.TrackFX_AddByName(track, plugin, false, -1)
  if fx < 0 then return nil, false end
  local found = preset == nil or reaper.TrackFX_SetPreset(track, fx, preset)
  return fx, found
end

local function new_track(index, name)
  reaper.InsertTrackAtIndex(index, true)
  local tr = reaper.GetTrack(0, index)
  reaper.GetSetMediaTrackInfo_String(tr, "P_NAME", name, true)
  return tr
end

-- An empty MIDI item over the loop on a track, and its take.
local function midi_item(track, start, length)
  local item = reaper.CreateNewMIDIItemInProj(track, start, start + length, false)
  return reaper.GetActiveTake(item)
end

local function note(take, startQN, lengthQN, pitch, velocity)
  local ppqStart = reaper.MIDI_GetPPQPosFromProjQN(take, startQN)
  local ppqEnd = reaper.MIDI_GetPPQPosFromProjQN(take, startQN + lengthQN)
  reaper.MIDI_InsertNote(take, false, false, ppqStart, ppqEnd, 0, pitch, velocity, true)
end

local function main()
  local menu = FLAVOURS[1].name .. "|" .. FLAVOURS[2].name
  gfx.init("", 0, 0)
  gfx.x, gfx.y = gfx.mouse_x, gfx.mouse_y
  local choice = gfx.showmenu(menu)
  gfx.quit()
  if choice < 1 then return end
  local f = FLAVOURS[choice]

  reaper.Undo_BeginBlock()
  reaper.PreventUIRefresh(1)

  reaper.SetCurrentBPM(0, f.bpm, true)
  local startTime = reaper.GetCursorPosition()
  local startQN = reaper.TimeMap2_timeToQN(0, startTime)
  local loopEnd = reaper.TimeMap2_QNToTime(0, startQN + 16)
  local length = loopEnd - startTime

  local base = reaper.CountTracks(0)
  local missing = {}
  local function check(ok, what) if not ok then missing[#missing + 1] = what end end

  -- The folder with the tape on it.
  local folder = new_track(base, f.folder)
  reaper.SetMediaTrackInfo_Value(folder, "I_FOLDERDEPTH", 1)
  local fx, ok = add_fx(folder, "Diesl Tape", f.tape)
  check(fx, "Diesl Tape (not installed?)"); if fx then check(ok, "Tape preset " .. f.tape) end

  local tracks = {}
  local layout = {
    { "Drums", "Diesl Drums", f.drums },
    { "Bass", "Diesl Synth", f.bass },
    { "Pad", "Diesl Synth", f.pad },
    { "Keys", "Diesl Synth", f.keys },
    { "Arp", "Diesl Synth", f.arp },
    { "Lead", "Diesl Synth", f.lead },
    { "Gated reverb", "Diesl Reverb", GATED_RETURN },
  }
  for i, t in ipairs(layout) do
    local tr = new_track(base + i, t[1])
    tracks[t[1]] = tr
    local fxi, found = add_fx(tr, t[2], t[3])
    check(fxi, t[2] .. " (not installed?)")
    if fxi then check(found, t[2] .. " preset " .. t[3]) end
    -- The synths and drums play from MIDI: arm-free, monitoring stays the user's call.
  end
  -- Close the folder on the last track.
  reaper.SetMediaTrackInfo_Value(tracks["Gated reverb"], "I_FOLDERDEPTH", -1)

  -- The drums feed the gated room; the snare is what lights it up.
  local send = reaper.CreateTrackSend(tracks["Drums"], tracks["Gated reverb"])
  reaper.SetTrackSendInfo_Value(tracks["Drums"], 0, send, "D_VOL", 0.35)

  -- The 4-bar idea.
  local drums = midi_item(tracks["Drums"], startTime, length)
  for bar = 0, 3 do
    local b = startQN + bar * 4
    note(drums, b, 0.25, 36, 112)            -- kick on 1 and 3
    note(drums, b + 2, 0.25, 36, 104)
    if f.hats == 16 then note(drums, b + 2.75, 0.25, 36, 90) end
    note(drums, b + 1, 0.25, 38, 110)        -- snare on 2 and 4
    note(drums, b + 3, 0.25, 38, 116)
    local step = 4 / f.hats
    for h = 0, f.hats - 1 do
      note(drums, b + h * step, step * 0.5, 42, (h % 2 == 0) and 90 or 64)
    end
  end
  if f.hats == 8 then note(drums, startQN + 15.5, 0.5, 46, 90) end
  note(drums, startQN, 1, 49, 100)           -- a crash on the one

  local bass = midi_item(tracks["Bass"], startTime, length)
  local pad = midi_item(tracks["Pad"], startTime, length)
  local keys = midi_item(tracks["Keys"], startTime, length)
  local arp = midi_item(tracks["Arp"], startTime, length)
  for bar = 0, 3 do
    local b = startQN + bar * 4
    local chord = f.chords[bar + 1]
    local root = chord[1] - 24
    for e = 0, 7 do                           -- driving eighths
      note(bass, b + e * 0.5, 0.4, root + ((e % 4 == 3) and 12 or 0), (e % 2 == 0) and 110 or 88)
    end
    for _, p in ipairs(chord) do
      note(pad, b, 4, p, 80)                  -- held chords
      note(arp, b, 4, p + 12, 96)             -- the arp plays them in the song's tempo
      note(keys, b + 1.5, 0.5, p + 12, 90)    -- an offbeat stab
      note(keys, b + 3.5, 0.5, p + 12, 84)
    end
  end
  for _, take in ipairs({ drums, bass, pad, keys, arp }) do reaper.MIDI_Sort(take) end
  midi_item(tracks["Lead"], startTime, length) -- empty: your melody

  -- Loop the four bars.
  reaper.GetSet_LoopTimeRange(true, true, startTime, loopEnd, false)
  reaper.GetSetRepeat(1)

  reaper.PreventUIRefresh(-1)
  reaper.TrackList_AdjustWindows(false)
  reaper.UpdateArrange()
  reaper.Undo_EndBlock("Diesl: New synthwave song (" .. f.folder .. ")", -1)

  if #missing > 0 then
    msg("Made, but these were not found:\n- " .. table.concat(missing, "\n- ")
        .. "\n\nInstall the plugins (scripts/deploy.sh in diesl-audio) and rescan VST3 in Reaper.")
  end
end

main()
