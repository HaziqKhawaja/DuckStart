# DuckStart

A Kickstart 2–inspired tempo-synced volume ducking plugin built with **C++20**, **JUCE 8**, and **CMake** (targeting **VST3**, **AU**, and **Standalone**).

## Features
- **3 Trigger Modes**:
  - **Sync**: Locks to DAW transport PPQ (with free-running fallback in Standalone/stopped transport).
  - **MIDI**: Sample-accurate one-shot ducking triggered by incoming MIDI notes.
  - **Audio Sidechain**: Routes an external kick track via the optional stereo Sidechain bus with adjustable threshold and anti-double-trigger holdoff.
- **8 Preset Ducking Curves**: Visual bottom curve bar (*Classic*, *Tight*, *Deep Chain*, *Sub Free*, *Freeform S*, *Sharp Cut*, *Gentle*, *Double*).
- **Real-Time 60 FPS Oscilloscope**: Lock-free phase-synchronized waveform display showing dry input, ducked wet output, active gain curve, and toggleable **Kick Ghost** sidechain overlay. Drag horizontally directly on the scope to shift phase offset (double-click to reset).
- **Anti-Click Smoothing**: Fast asymmetric gain slew prevents clicks on sharp beat wraps and mid-cycle retriggers.

## Build & Test

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

On macOS, `COPY_PLUGIN_AFTER_BUILD` automatically installs:
- VST3 → `~/Library/Audio/Plug-Ins/VST3/DuckStart.vst3`
- AU → `~/Library/Audio/Plug-Ins/Components/DuckStart.component`
- Standalone → `build/DuckStart_artefacts/Release/Standalone/DuckStart.app`

### Audio Unit Validation (macOS)
```bash
auval -v aumf Dkst Dkst
```
