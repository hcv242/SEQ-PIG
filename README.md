# SEQ PIG (VST3)

Pigments-style step sequencer / arpeggiator. It's the VST3 version of the SEQ_PIG
Max for Live device: 6 lanes (On, Pitch, Oct, Vel, Prob, Gate), per-lane randomness,
dividers and lengths, Regen with Undo/Redo, Auto Regen, 26 Pigments scales with Snap,
Seq and Arp modes (17 arp patterns), Poly / Mono / Legato, swing, Reset, transpose.
It follows the host's tempo and song position (starting at bar 1 step 5 plays step 5),
including loops.

## Download a ready-built plugin (GitHub Actions)

Every push builds the plugin on GitHub. Open the repository's **Actions** tab, click the
latest **Build SEQ PIG** run, and download **SEQ_PIG_VST3_macOS** (or **..._Windows**)
from *Artifacts* at the bottom.

macOS: unzip twice (GitHub zips the zip), then in Terminal:

    xattr -dr com.apple.quarantine "SEQ PIG.vst3"
    cp -R "SEQ PIG.vst3" ~/Library/Audio/Plug-Ins/VST3/

The first line removes the "downloaded from the internet" flag; without it macOS may
refuse to load an unsigned plugin.

## Build (macOS)

1. Install the tools once:
   - `xcode-select --install`
   - `brew install cmake`  (Homebrew: https://brew.sh)
2. In Terminal, in this folder:
   `./build.sh`

It downloads JUCE, runs the engine tests, builds a Universal (Apple Silicon + Intel)
plugin and installs it to `~/Library/Audio/Plug-Ins/VST3/SEQ PIG.vst3`.

Windows: `cmake -B build` then `cmake --build build --config Release --target SEQ_PIG_VST3`
(Visual Studio 2022 with C++). The plugin is copied to the system VST3 folder.

## Using it in Ableton Live

Live doesn't load VST3 plugins in the MIDI-effect slot, so SEQ PIG goes on its own
track and sends its notes to your instrument track:

1. **Track 1 (MIDI):** load **SEQ PIG**. Arm the track so your keyboard reaches it.
2. **Track 2 (MIDI):** load your instrument. Set **MIDI From** to *Track 1*, the second
   menu to **SEQ PIG**, and **Monitor** to *In*.
3. Hold a key: SEQ PIG plays the pattern while keys are held (like Pigments).
   With Live playing, the step follows the song position.

If SEQ PIG doesn't appear in Track 2's second MIDI From menu, your Live version isn't
passing MIDI from VST3 plugins. Use the Max for Live version there.

Settings and the pattern are saved with the Live set.

## Mouse gestures on the grid

- Click/drag in a lane: set step values. Shift-drag: scale the whole lane.
- Lane label: arrows rotate the lane; click the dice to regen that lane, drag it to set
  the randomness; click `x1` / `/n` to change the lane divider (shift-click goes back);
  drag the yellow number to set the lane length; alt-click the name to reset the lane.
- Click a step number to lock that step from Regen.

## Source

- `Source/SeqEngine.*` – the sequencer (no JUCE), tested by `tests/engine_test.cpp`.
- `Source/PluginProcessor.*` – parameters, MIDI in/out, host sync, saved state.
- `Source/PluginEditor.*` – the grid and controls.

## Presets

Click **Presets** (bottom right) to open the presets panel below the sequencer (the window grows); click **Close Presets** to hide it.

- **Save**: type a name and tags (comma separated), then press Save. Using an existing name asks before replacing it.
- **Load**: double-click a preset, or select it and press Load. **Prev / Next** step through the list.
- **Favourites**: click the star in the list, or the **Fav** button. **Favs only** hides the rest. Favourites sort to the top.
- **Tags**: click tags under *Filter by tag* to show only presets that have all of them. **Set Tags** retags the selected preset without changing it.
- **Delete** (click twice) moves the preset to the Trash / Recycle Bin.

Preset files (`.seqpig`) are kept in `~/Library/Application Support/SEQ PIG/Presets` (Mac) or `%APPDATA%\SEQ PIG\Presets` (Windows), so you can back them up or share them.

### Factory presets

14 acid patterns (Acid 1–9, Acid Sour 1–5) are installed into the presets folder the first time the plugin opens, tagged `factory`, `acid` / `acid sour` and `slide`. They use **Poly** play mode. Where the original pattern has a slide, the note before the slide step has a 115% gate, so it overlaps the next note: put your synth in mono/legato mode with glide (portamento) to hear the slides. A long gate into the same pitch ties the notes, like a 303.

Deleted factory presets don't come back. To reinstall them, delete the hidden `.factory-presets-v1` file in the presets folder.
