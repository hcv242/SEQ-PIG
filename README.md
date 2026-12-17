# SEQ-P (VST3)

Pigments-style step sequencer / arpeggiator. It's the VST3 version of the SEQ_PIG
Max for Live device: 6 lanes (On, Pitch, Oct, Vel, Prob, Gate), per-lane randomness,
dividers and lengths, Regen with Undo/Redo, Auto Gen, 26 Pigments scales with Snap,
Seq and Arp modes (17 arp patterns), Legato / Mono / Legato all, swing, Reset, transpose.
It follows the host's tempo and song position (starting at bar 1 step 5 plays step 5),
including loops.

## Download a ready-built plugin

The GitHub build runs only when you start it: open the repository's **Actions** tab, pick **Build SEQ-P**, click **Run workflow**. When it finishes, the downloads are under **Artifacts** on that run's page.
 (GitHub Actions)

Every push builds the plugin on GitHub. Open the repository's **Actions** tab, click the
latest **Build SEQ-P** run, and download **SEQ-P_VST3_macOS** (or **..._Windows**)
from *Artifacts* at the bottom.

macOS: unzip twice (GitHub zips the zip), then in Terminal:

    xattr -dr com.apple.quarantine "SEQ-P.vst3"
    cp -R "SEQ-P.vst3" ~/Library/Audio/Plug-Ins/VST3/

The first line removes the "downloaded from the internet" flag; without it macOS may
refuse to load an unsigned plugin.

## Build (macOS)

1. Install the tools once:
   - `xcode-select --install`
   - `brew install cmake`  (Homebrew: https://brew.sh)
2. In Terminal, in this folder:
   `./build.sh`

It downloads JUCE, runs the engine tests, builds a Universal (Apple Silicon + Intel)
plugin and installs it to `~/Library/Audio/Plug-Ins/VST3/SEQ-P.vst3`.

## Build (Windows)

1. Install the tools once:
   - **Git**: https://git-scm.com/download/win
   - **CMake**: https://cmake.org/download/ (Windows x64 installer; tick *Add CMake to the system PATH*)
   - **Visual Studio Community** (free): https://visualstudio.microsoft.com/ with the workload
     **Desktop development with C++**
2. Get the code once (in a Command Prompt): `git clone https://github.com/hcv242/SEQ-PIG.git`
3. Every time: close Live, then in the `SEQ-PIG` folder run `git pull` and `build.bat`
   (or double-click `build.bat`).

It downloads JUCE, runs the engine tests, builds the plugin and copies it to
`C:\Program Files\Common Files\VST3\SEQ-P.vst3` (Windows asks for permission once per build).
Live has to be closed while it copies: Windows can't replace a plugin that is loaded.

## Using it in Ableton Live

Live doesn't load VST3 plugins in the MIDI-effect slot, so SEQ-P goes on its own
track and sends its notes to your instrument track:

1. **Track 1 (MIDI):** load **SEQ-P**. Arm the track so your keyboard reaches it.
2. **Track 2 (MIDI):** load your instrument. Set **MIDI From** to *Track 1*, the second
   menu to **SEQ-P**, and **Monitor** to *In*.
3. Hold a key: SEQ-P plays the pattern while keys are held (like Pigments).
   With Live playing, the step follows the song position.

If SEQ-P doesn't appear in Track 2's second MIDI From menu, your Live version isn't
passing MIDI from VST3 plugins. Use the Max for Live version there.

Settings and the pattern are saved with the Live set.

## Mouse gestures on the grid

- Click/drag in a lane: set step values. Shift-drag: scale the whole lane.
- Lane label: arrows rotate the lane; click the dice to regen that lane, drag it to set
  the randomness; click `x1` / `/n` to change the lane divider (shift-click goes back);
  drag the yellow number to set the lane length; alt-click the name to reset the lane.
- Click a step number to lock that step from Regen.
- **Alt-click a step** (Option-click on Mac) to lock just that step of that track: it gets a gold frame and a padlock, and Regen and Auto Gen leave it alone while the other tracks' values at that step still change. Also in the track's right-click menu (Lock ... on step N).
- **EDIT ALL** (top left): while it's lit, changing one track's CHANCE, DIV, LENGTH (or end marker), ROTATE, dice (Regen) or Alt-click reset does the same to every track.
- **Right-click a step number** for **Copy**, **Cut**, **Paste**, **Duplicate** (into the next step), **Insert** (the later steps move right), **Delete** (the later steps move left), **Clear** and **Lock**. They work on all the step tracks of that step (ON, PITCH, OCT, GATE, VEL, PROB), with Undo. The same menu has **Copy steps 1-16 to 17-32** and **Remove the steps past each track's length** (those steps go back to their defaults, ON switched off), for the whole pattern.
- **Right-click the steps** of a track for ready-made patterns (each with Undo; 16 steps, repeated on 17-32):
  - **ON**: rhythms: All on / off, Four on the floor, 8ths, Off-beats, Gallop, Backbeat, Half-time, Tresillo 3-3-2, Son and Rumba clave, Bossa nova, Dembow, Dotted 8ths, Acid 303, Techno roll, Syncopated funk, UK garage, Sparse, Fill at the end.
  - **PITCH**: *Transpose up / down* by 1-12 semitones (past an octave it moves the OCT track too), and pitch patterns: Root, Octave bounce, Root - fifth, Root - fifth - octave, Major / Minor arp, Minor arp up/down, Minor pentatonic run, Walking bass, Acid line 1 and 2, Dub, Phrygian riff, Semitone trill, Chromatic climb.
  - **OCT**: octave rhythms: up/down on the beats or off-beats, every other step, Gallop, Tresillo 3-3-2, Acid jumps, Octave hops, Climb per beat, Drop on the last beat, Up on the backbeat.
  - **VEL**: Flat, accents on beats / off-beats, Backbeat, Tambourine 16ths, Tambourine (Motown), Shaker, Hi-hat, Ghost notes, Tresillo accents, Swell per beat, Crescendo, Decrescendo, Humanize.
  - **PROB**: All 100%, Sure beats / loose rest, Off-beats 50%, Sparse, Ghost layer, Humanize, Fill at the end, Fade out / in, Random-ish.
  - **GATE**: 50%, Staccato, Very short, Legato, Slide all, Long, Short - long, Long on the beats / off-beats, Gallop, Slide every 4th, Acid slides, Swell, Decay.
- Steps 1, 5, 9, 13 (17, 21, 25, 29) have a slightly darker background: they mark the beats.

## Source

- `Source/SeqEngine.*` – the sequencer (no JUCE), tested by `tests/engine_test.cpp`.
- `Source/PluginProcessor.*` – parameters, MIDI in/out, host sync, saved state.
- `Source/PluginEditor.*` – the grid and controls.

## Presets

Factory preset names are scientific words (planets, moons, elements, particles, constellations, stars, minerals, places), followed by the note or chord from the original file name when there was one (e.g. *Hydra A*, *Barbados Bbm*). Use the **tags** to find a kind of preset.

The preset browser is in the bottom-right corner, under the sequencer controls.

- **Save**: type a name and tags (comma separated), then press Save. Using an existing name asks before replacing it.
- **Load**: double-click a preset. **< / >** load the previous/next one. Right-click a preset for Load, Favourite, **Rename**, **Show in Finder** (Explorer on Windows) and Delete.
- **Favourites**: click the star in the list. **Favs** hides the rest. The list stays A–Z, so a starred preset stays where it is.
- **Tags**: the tag menu shows only presets with that tag. **Tag** gives the selected preset the tags typed next to it, without changing its pattern.
- **Delete** (right-click menu) moves the preset to the Trash / Recycle Bin.

Preset files (`.seqp`) are kept in `~/Library/Application Support/SEQ-P/Presets` (Mac) or `%APPDATA%\SEQ-P\Presets` (Windows), so you can back them up or share them.

### Factory presets

The factory presets are the `.seqp` files in the [`FactoryPresets`](FactoryPresets) folder of this repository (698 presets: acid patterns, generative modal and funk, and basslines from MIDI). They are built into the plugin and installed into the presets folder the first time a new version opens, tagged `factory`. Favourites are kept by name.

To change the factory set, put your edited `.seqp` files in `FactoryPresets` (and delete the ones you don't want), then rebuild.

Deleted factory presets don't come back. To reinstall them, delete the hidden `.factory-presets-v14` file in the presets folder.

## Locking steps

The top row (marked **LOCK**) holds the step numbers. Click a number to lock that step: it shows a padlock, and Regen / Auto Gen won't change it. Click again to unlock.

## CC tracks (curves)

The bottom track sends a MIDI CC as a curve you draw (MSEG). The track name shows the controller, e.g. **CC 74**: click it for a list, or drag up/down or scroll on it. **CC off** sends nothing.

- **More CC tracks**: the small **+** under the name of the last CC track adds another (up to 4), each with its own controller, curve, colour and ROTATE / CHANCE / DIV / LENGTH. **−** removes a track (the ones below move up). The window grows by one row per track. Also in the CC name menu and the curve's right-click menu.
- **Shapes**: right-click an empty spot on a curve for ready-made curves, in three menus:
  - **Shapes**: Triangle, Ramp up/down, Square, Pulse 25%, Sine, Exp rise/fall, S-curve, Bounce, 4 Steps, Triangle x2, Saw x2, Flat, Random.
  - **LFO**: Sine, Triangle, Saw up, Saw down, Square at x1, x2, x4 or x8 cycles across the curve; S&H (random steps) and Smooth random with 4, 8, 16 or 32 steps.
  - **Rhythmic**: Gate 1/4, 1/8, 1/16, Off-beat (house), Dotted 1/8, Tresillo 3-3-2, Clave 3-2, Trance gate, Sidechain pump 1/4 and 1/8, Pluck 1/4 and 1/8, Accents 1/16, Stutter, Build-up. They are laid out on 16 steps across the curve, so with the CC track's LENGTH at 16 (and Rate 1/16) they sit on the beat.
  - **Invert** (upside down) and **Reverse** (back to front). **Undo** brings the previous curve back.

- The curve spans one pass of the CC track: its **LENGTH** (× **DIV**) steps. New patterns start with a triangle (0 → 127 → 0).
- **Click** to add a point, **drag** a point to move it (**Shift** snaps it to the steps), **double-click** or **right-click** a point to delete it. **Alt-drag** a segment up/down to bend it. Up to 64 points; the first and last stay at the start and end.
- It is sent as smooth CC (8 values per step), only when the value changes, whether notes play or not, locked to the sequencer (Rate, Reset, Live's position and loops). Export / Drag include it.
- **ROTATE** shifts the curve by one step, **CHANCE** + Regen move the points' heights (the drawn curve shows as a thin line), **Undo** brings it back.

## Hints

Rest the mouse on any control for a hint about what it does and how to change it. Every rotate arrow, step cell, step number, box and label has its own hint. Untick **Hints** (bottom right) to turn them off; the setting is remembered for every SEQ-P (stored in `SEQ-P/settings.xml` next to the presets folder).

### Generative modal presets

16 presets (tags `generative`, `modal` and the mode: dorian, phrygian, lydian, mixolydian, aeolian, ionian, locrian, melodic minor) that keep changing while Live plays, always inside one mode.

- **Auto Gen** re-rolls them every 1–8 bars; each track's **CHANCE** sets how much it changes.
- Regen picks notes by the scale's weights, so each mode's colour note comes up (Dorian's major 6th, Phrygian's ♭2, Lydian's ♯4, Mixolydian's ♭7, Aeolian's ♭6, Locrian's ♭5).
- Tracks have different **LENGTH**s and **DIV**s, so they drift against each other.
- Step 1 (and in some, step 9) is **locked** on the root note, so the mode stays anchored.
- All run at 1/16.
- Hold one key: it's the root of the mode. Lock steps you like, or set Auto Gen to Off to freeze a variation.

### Generative funk presets

32 presets (tags `generative`, `funk`, `jazzy` and the scale) in jazzy scales: Dorian, Mixolydian, Melodic Minor, Blues, Minor and Major Pentatonic, Lydian, Groover, Swinggity, Harmonic Minor, Contrasting Minor. 16 steps at 1/16 with swing (54–62%), syncopated rhythms with ghost notes (quiet, played 65–85% of the time), downbeat accents, octave pops, short staccato gates and a few slides (Legato mode). Auto Gen re-rolls notes, accents and octaves every 2–4 bars; the tracks have different lengths so the groove shifts; step 1 is locked on the root.

## 32 steps

Tracks can be up to 32 steps. New patterns use 16. Raise **Len** (right panel) and each track's **LENGTH** to use more. The grid shows 16 steps when **Len** is 16 or less, and all 32 at half width when Len is more than 16. You can also drag a track's **end marker** (the grey line where it ends) left or right to set its LENGTH.

### Bassline presets (from MIDI)

636 basslines converted from MIDI files (tags `bassline`, the pack and folder names, and `slide`). Exact duplicates were removed (their tags were merged into the copy that was kept). Each one:

- starts at the bar where the line begins and uses its first 32 steps (16 if it fits in one bar, or if its second bar repeats the first exactly);
- keeps the notes exactly as written (Scale **Chromatic**, **Snap off**), one octave below the key in its file name: hold that key and it plays an octave lower than the MIDI file;
- plays in **Legato** mode, so slides work like in the originals: where two notes overlap, the first note's gate reaches just past the start of the next, and a mono/legato synth with glide slides there (and only there);
- holds notes longer than 2 steps as ties (the same pitch on the next steps, overlapping);
- has no randomness (CHANCE 0, Auto Gen Off).

The chord pads (AS MICRO HOUSE/Pad) were left out: SEQ-P plays one note per step.

## MIDI loops

The **MIDI** row (bottom right):

- **Load**: opens a `.mid` file and puts it into the steps (you can also drop a `.mid` file anywhere on the plugin). Same rules as the bassline presets: up to 32 steps from the bar where the line starts, overlapping notes become slides (Legato mode), notes longer than 2 steps become ties, pitches exactly as written (Chromatic, Snap off), an octave lower than the file, relative to the key in the file name. **Undo** brings the previous pattern back.
- **Export**: saves what SEQ-P plays as a `.mid` file, rendered by the sequencer itself (gates, slides, ties, swing, CC), as if C3 is held, for one full cycle of all tracks (up to 128 steps), at Live's tempo.
- **Drag**: drag it onto a MIDI track or clip slot in Live to drop the same MIDI clip there.
