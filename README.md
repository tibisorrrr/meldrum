# Melody and Drum Forge

A VST3 plugin that **generates MIDI**: melodies and drum patterns, rule-based and seeded (same seed = same result).
It makes no sound itself. It sends MIDI to your own synths and drum kits, and exports MIDI files.

## Status (read this first)

| Part | State |
|---|---|
| Generators, playback timing, MIDI export, state saving | Compiled and tested on Linux with g++ (about 209,000 automated checks, all passing) |
| Plugin and UI code | Syntax-checked against JUCE 8.0.4 on Linux. **Not run** |
| Windows VST3 build | **Not run by the author.** The GitHub workflow builds it and runs the tests. A green tick means it built and the tests passed |
| FL Studio behaviour (loading, MIDI routing, drag and drop) | **Not tested** |

## Install (Windows)

1. Open the **Actions** tab, open the newest green run, download the artifact **Melody-Drum-Forge-Windows-x64**, unzip it.
2. Copy the folder `Melody and Drum Forge.vst3` into `C:\Program Files\Common Files\VST3\`.
3. FL Studio: Options > Manage plugins > **Find installed plugins** (check VST3 is ticked).

## Use in FL Studio (MIDI out)

A VST3 cannot be a "MIDI effect", so this is an instrument that outputs MIDI. FL routes MIDI by port number:

1. Add *Melody and Drum Forge* to a channel. Open its plugin settings (gear icon) > **Settings** tab and set **Output port** to e.g. 1.
2. On your synth channel open the same Settings tab and set **Input port** to 1.
3. Press play. Melody goes out on MIDI channel 1, drums on channel 10 (changeable in the Settings tab).

If a synth gets no notes, check the port numbers first, then the MIDI channel.

## Using the plugin

* **Generate** makes a new result (new seed). **Same seed** regenerates after you change a setting. **Variation** changes part of it.
* Tabs: Melody, Drums, Combined (the drums guide the melody), Presets (20 genres + your own), Settings.
* **Lock** a lane, the melody or all drums to keep them while you generate the rest.
* Piano roll: click to add a note (drag for length), drag to move, drag the right edge to resize, right-click or double-click to delete, mouse wheel on a note for velocity, Ctrl for a finer grid.
* Drum grid: click to add or remove a hit, drag a hit up/down for velocity, Shift+click for probability, right-click clears a cell. Lane buttons: M mute, S solo, L lock, R regenerate lane, ? randomize lane, C clear, < > shift.
* **Export MIDI** writes a standard MIDI file (melody, drums, or both on two tracks). **Drag MIDI** drops the file into the DAW.
* Time signatures 4/4, 3/4, 6/8. Lengths 1 to 16 bars.

## Build yourself

```
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release
```
Tests only (no JUCE download): `cmake -B build -DMDF_BUILD_PLUGIN=OFF`.

The CMake file finds sources in any folder, so a flat or nested upload both work.

## Layout

* `Source/` engine (no JUCE): `Theory`, `MelodyGenerator`, `DrumGenerator`, `PlaybackEngine` (lock-free MIDI scheduler), `MidiExporter`, `ProjectState`, `Forge`.
* `Source/` plugin: `PluginProcessor`, `PluginEditor`, `MelodyView`, `DrumGrid`, `ParamControl`, `PresetManager`, `Theme`.
* `Tests/` engine tests, run by CTest.

## Known limits

* No automatable parameters yet: all settings are saved with the project, but cannot be automated.
* FL Studio may alter some MIDI messages such as pitch bend; this plugin only sends notes.
* Probability hits are decided per playback cycle from the seed, so they repeat the same way each time you press play.
