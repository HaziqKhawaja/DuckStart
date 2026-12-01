# DuckStart

A Kickstart 2–inspired tempo-synced volume ducking plugin built with **C++20**, **JUCE 8**, and **CMake** (targeting **VST3**, **AU** on macOS, and **Standalone**).

## Features
- **3 Trigger Modes**:
  - **Sync**: Locks to DAW transport PPQ (with free-running fallback in Standalone/stopped transport).
  - **MIDI**: Sample-accurate one-shot ducking triggered by incoming MIDI notes.
  - **Audio Sidechain**: Routes an external kick track via the optional stereo Sidechain bus with adjustable threshold and anti-double-trigger holdoff.
- **8 Preset Curves + Custom Draggable Curve Editor**: Visual bottom curve bar (*Classic*, *Tight*, *Deep Chain*, *Sub Free*, *Freeform S*, *Sharp Cut*, *Gentle*, *Double*, plus a live *Custom* slot). Drag nodes directly on the oscilloscope, drag midpoint diamond handles to bend segment curvature, double-click to add nodes, and right-click (or double-click a node) to delete. Custom shapes persist in DAW project/preset state via a lock-free audio snapshot store.
- **Band Split Crossover (24 dB/oct Linkwitz-Riley)**: Phase-coherent LR4 TPT SVF crossover (`Off` / `Low` / `High`, 40 Hz – 4 kHz) so you can duck only the low end (leaving highs crisp) or duck only the highs while keeping sub intact.
- **Real-Time 60 FPS Oscilloscope**: Lock-free phase-synchronized waveform display showing dry input, ducked wet output, active gain curve, and toggleable **Kick Ghost** sidechain overlay. Drag horizontally on empty scope background to shift phase offset.
- **Anti-Click Smoothing**: Fast asymmetric gain slew prevents clicks on sharp beat wraps and mid-cycle retriggers.

---

## Build & Install

On a fresh clone, CMake automatically fetches JUCE 8 via `FetchContent` (unless a local checkout exists at `external/JUCE`).

### macOS (VST3, AU, Standalone)

**Prerequisites**
- Xcode Command Line Tools (`xcode-select --install`)
- [Homebrew](https://brew.sh/) with CMake & Ninja:
  ```bash
  brew install cmake ninja
  ```

**Build & Test**
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

**Installed Locations (automatic)**
- **VST3**: `~/Library/Audio/Plug-Ins/VST3/DuckStart.vst3`
- **AU**: `~/Library/Audio/Plug-Ins/Components/DuckStart.component`
- **Standalone**: `build/DuckStart_artefacts/Release/Standalone/DuckStart.app`

---

### Windows (VST3, Standalone)

> **Note:** Audio Units (`.component`) are macOS-only. On Windows, the project builds **VST3** and **Standalone**.

**Prerequisites**
- [Visual Studio 2022](https://visualstudio.microsoft.com/) (Community or Build Tools) with the **Desktop development with C++** workload
- [CMake](https://cmake.org/download/) (3.22+) and [Git](https://git-scm.com/download/win) on your `PATH`

**Build & Test (PowerShell)**

*Option A — Auto-install system-wide (run PowerShell **as Administrator**):*
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```
This installs `DuckStart.vst3` automatically to `C:\Program Files\Common Files\VST3\DuckStart.vst3`.

*Option B — Standard (non-admin) PowerShell:*
Copying into `C:\Program Files\Common Files\VST3\` requires Administrator privileges. Disable auto-copy and copy to your per-user VST3 folder instead:
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64 -DDUCKSTART_COPY_PLUGIN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

# Install for the current user (no admin needed)
New-Item -ItemType Directory -Force "$env:LOCALAPPDATA\Programs\Common\VST3" | Out-Null
Copy-Item -Recurse -Force "build\DuckStart_artefacts\Release\VST3\DuckStart.vst3" "$env:LOCALAPPDATA\Programs\Common\VST3\"
```

**Output Locations**
- **VST3 (built)**: `build\DuckStart_artefacts\Release\VST3\DuckStart.vst3`
- **VST3 (system install)**: `C:\Program Files\Common Files\VST3\DuckStart.vst3`
- **VST3 (user install)**: `%LOCALAPPDATA%\Programs\Common\VST3\DuckStart.vst3`
- **Standalone**: `build\DuckStart_artefacts\Release\Standalone\DuckStart.exe`

---

## Plugin Validation

### Cross-Platform VST3 Validation (`pluginval`)
Download [pluginval](https://github.com/Tracktion/pluginval/releases) and run:
```bash
# macOS
pluginval --strictness-level 5 --validate ~/Library/Audio/Plug-Ins/VST3/DuckStart.vst3

# Windows (PowerShell)
pluginval.exe --strictness-level 5 --validate "C:\Program Files\Common Files\VST3\DuckStart.vst3"
```

### macOS Audio Unit Validation (`auval`)
```bash
auval -v aumf Dkst Dkst
```
