# SIGNALIZER

SIGNALIZER is a free, open-source real-time audio spectrum analyser. It runs as a
**VST3 plugin** (and **AU** on macOS) inside a DAW, and as a **standalone app** that analyses
the sound your computer plays. SIGNALIZER only measures — it never changes the audio.

## Screenshot

<!-- Screenshot placeholder: replace the image below when the UI changes. -->
<p align="center">
  <img src="Manual/images/01-main-window.png" alt="SIGNALIZER main window" width="100%">
</p>

## Features

### VST3 / AU plugin

- Real-time FFT spectrum curve: FFT size 512 to 16384, eight window functions, 0 % to 93.75 %
  overlap.
- Third-octave and full-octave bars from 10 Hz to 25 kHz, drawn as peak envelopes.
- Display slope from -18 to +18 dB per octave and Display Gain from -24 to +24 dB.
- Level range from 30 to 144 dB, with 16 BIT and 24 BIT quick buttons.
- Channel selection (L/R, L, R), Freeze, and three compare-curve slots with editable colours.
- Target curve with slope, position, colour and eight presets.
- AVERAGE time in milliseconds or tempo-synced note values from 1/128 to 8/1.
- Mouse readout with frequency, level and note name (A4 reference 415 to 465 Hz, MIDI or
  scientific note naming).
- Zoom and scroll on both axes, scrollbars and a resizable window.
- Settings panel in its own window that stays above the plugin and can be moved anywhere on
  the desktop.
- Built-in manual: English is embedded in the program; the PDFs of the other 29 languages
  are installed with the program and selected in the MANUAL LANGUAGE menu.

### Standalone app

- Analyses the sound your computer plays in real time, with the same engine and controls as
  the plugin.
- **Windows:** captures system audio through WASAPI loopback. No extra driver is needed.
- **macOS:** captures system audio through a CoreAudio input. Install a loopback driver such
  as BlackHole and route the system output to it; SIGNALIZER selects the loopback driver
  automatically.
- The standalone app does not play audio back.
- Remembers its last settings, window position and audio device between sessions.

## Installation

Prebuilt packages for Windows are published on the [Releases](../../releases) page when
available. macOS is not part of the release yet (see [macOS](#macos)). The manual steps
below work with a release package or with the artefacts of a
[build from source](#build-from-source).

**System requirements:** 64-bit Windows (x64) or macOS 10.13 or later. For the plugin, use a
DAW that supports VST3 (or AU on macOS).

### Windows

**Release package:** `Signalizer-Windows.zip` contains the VST3 plugin (`SIGNALIZER.vst3`)
and the standalone app (`SIGNALIZER.exe`). Extract the ZIP and follow the manual steps
below.

**Installer:** If `SIGNALIZER-<version>-win64.exe` is attached to the Releases page, run it
and select the VST3 plugin, the standalone app, or both. It creates a Start Menu entry and
installs:

- VST3 plugin: `C:\Program Files\Common Files\VST3\SIGNALIZER.vst3`
- Standalone app: `C:\Program Files\SIGNALIZER\SIGNALIZER.exe`
- User manuals: `C:\Program Files\SIGNALIZER\Manuals`

**Manual installation of the VST3 plugin:**

1. Close your DAW.
2. Copy the complete `SIGNALIZER.vst3` folder to `C:\Program Files\Common Files\VST3\`.
   Administrator rights are required. The result must look like this:
   `C:\Program Files\Common Files\VST3\SIGNALIZER.vst3\Contents\...`
3. Start your DAW and rescan the VST3 plug-ins.

**Start the standalone app:** Double-click `SIGNALIZER.exe` (Start Menu entry or
`C:\Program Files\SIGNALIZER\SIGNALIZER.exe`). A build from source is located at
`build\SIGNALIZER_artefacts\Release\Standalone\SIGNALIZER.exe` and can be started directly
without installation.

### macOS

> **Not published yet:** Releases are Windows only. The macOS app has not been started on a
> real Mac yet. The separate `Build macOS` workflow (Actions > Build macOS > Run workflow)
> builds `Signalizer-macOS.zip` and keeps it as a workflow artifact; it is not attached to
> a release.

**Installer:** The package can be built on a Mac with `./installer/macos/build_installer.sh`
(see [Installers](#installers)). Run it and select the VST3 plugin, the Audio Unit (AU),
the standalone app and/or the user manuals. It installs:

- VST3 plugin: `/Library/Audio/Plug-Ins/VST3/SIGNALIZER.vst3`
- Audio Unit (AU): `/Library/Audio/Plug-Ins/Components/SIGNALIZER.component`
- Standalone app: `/Applications/SIGNALIZER.app`
- User manuals: `/Library/Application Support/SIGNALIZER/Manuals`

**Manual installation of the VST3 plugin:**

1. Quit your DAW.
2. Copy the complete `SIGNALIZER.vst3` bundle to one of these folders:
   - `/Library/Audio/Plug-Ins/VST3/` for all users (administrator rights required), or
   - `~/Library/Audio/Plug-Ins/VST3/` for the current user only.
3. Optional: copy `SIGNALIZER.component` to `/Library/Audio/Plug-Ins/Components/` or
   `~/Library/Audio/Plug-Ins/Components/` to install the AU version.
4. Start your DAW and rescan the plug-ins.

**Start the standalone app:** Open `SIGNALIZER.app` (in `/Applications` or at
`build/SIGNALIZER_artefacts/Release/Standalone/SIGNALIZER.app` after a build from source).
To analyse the sound your Mac plays, install a loopback driver such as BlackHole and route
the system output to it.

> **Unsigned builds:** The macOS builds from source and from the `Build macOS` workflow are
> not signed with an Apple Developer ID, so Gatekeeper blocks them on first use. Allow the
> app under **System Settings > Privacy & Security** (click **Open Anyway**), or remove the
> quarantine flag in Terminal:
>
> ```bash
> xattr -cr /Applications/SIGNALIZER.app
> ```
>
> For the VST3 and AU plug-ins, run the same command on the installed bundles, for example:
>
> ```bash
> sudo xattr -cr /Library/Audio/Plug-Ins/VST3/SIGNALIZER.vst3
> sudo xattr -cr /Library/Audio/Plug-Ins/Components/SIGNALIZER.component
> ```
>
> Prefix `xattr` with `sudo` if macOS reports "Operation not permitted" (for example for
> bundles installed in system folders). If you installed a plug-in in your user folder
> (`~/Library/...`), use that path instead.

## Build from source

### Requirements

- CMake 3.22 or newer.
- A C++20 compiler: Visual Studio 2022 on Windows, Xcode or Clang on macOS, GCC 11+ or
  Clang on Linux.
- Git. CMake downloads JUCE 8.0.9 automatically on the first configure. To use a local JUCE
  checkout instead, set `-DSIGNALIZER_JUCE_PATH=/path/to/JUCE`.

### Windows

Run these commands in a Developer Command Prompt or any shell with CMake on `PATH`:

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target SIGNALIZER_Standalone SIGNALIZER_VST3
```

### macOS

```bash
cmake -S . -B build -G Xcode
cmake --build build --config Release --target SIGNALIZER_All
```

### Linux (VST3 and Standalone only)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target SIGNALIZER_Standalone SIGNALIZER_VST3
```

### Build results

The build writes its artefacts to `build/SIGNALIZER_artefacts/Release/`:

- `Standalone/SIGNALIZER.exe` (or `Standalone/SIGNALIZER.app` on macOS)
- `Standalone/Manuals/*.pdf` on Windows: the user manuals, copied from `Manual/pdf` on
  every build of the standalone target. The app reads this folder before older copies in
  `%APPDATA%\SIGNALIZER\Manuals`.
- `VST3/SIGNALIZER.vst3`
- `AU/SIGNALIZER.component` on macOS
- Tests: `build/SIGNALIZER_SelfTest_artefacts/Release/` and
  `build/SIGNALIZER_PathTest_artefacts/Release/`

### CMake options

| Option | Default | Meaning |
| --- | --- | --- |
| `SIGNALIZER_BUILD_VST3` | `ON` | Build the VST3 plugin |
| `SIGNALIZER_BUILD_AU` | `ON` | Build the Audio Unit (macOS only) |
| `SIGNALIZER_BUILD_STANDALONE` | `ON` | Build the standalone app |
| `SIGNALIZER_COPY_PLUGINS_AFTER_BUILD` | `OFF` | Copy built plugins into the system plugin folder |
| `SIGNALIZER_JUCE_PATH` | empty | Local JUCE checkout; empty downloads JUCE 8.0.9 |
| `SIGNALIZER_JUCE_TAG` | `8.0.9` | JUCE git tag used for the download |
| `SIGNALIZER_BUILD_SELFTEST` | `ON` | Build the DSP self-test console app |
| `SIGNALIZER_BUILD_PATHTEST` | `ON` | Build the `processBlock` level test console app |
| `SIGNALIZER_BUILD_MANUALSHOTS` | `OFF` | Build the manual screenshot tool |

### Tests

Windows example:

```bat
cmake --build build --config Release --target SIGNALIZER_SelfTest SIGNALIZER_PathTest
build\SIGNALIZER_SelfTest_artefacts\Release\SIGNALIZER_SelfTest.exe
build\SIGNALIZER_PathTest_artefacts\Release\SIGNALIZER_PathTest.exe
```

`SIGNALIZER_SelfTest` checks the DSP engine: flatness of a sawtooth with +6 dB/oct slope,
octave bands, and absolute level calibration for 8 windows, 6 FFT sizes and 3 analysis
modes. `SIGNALIZER_PathTest` sends a calibrated 1 kHz sine through the real `processBlock()`
path and checks the peak bin of the spectrum frame. Both return exit code 0 when every case
passes.

### Installers

Build the Release artefacts first.

- **Windows (Inno Setup 6):** `ISCC.exe installer\windows\SIGNALIZER.iss` writes
  `dist\SIGNALIZER-<version>-win64.exe`. Use `/DAppVersion=...` or `/DBuildDir=...` to
  override the version or the artefact folder.
- **macOS (Xcode command line tools):** `./installer/macos/build_installer.sh` writes
  `dist/SIGNALIZER-<version>-macOS.pkg`. It needs macOS (`pkgbuild` and `productbuild`). Set
  `CODESIGN_IDENTITY="Developer ID ..."` to sign the bundles and the package; without it the
  bundles are signed ad hoc.

### User manual

The HTML sources are in `Manual/` (`manual.html` is English, `manual-<code>.html` are the
translations). `Manual/build-manuals.sh` renders all 30 languages to
`Manual/pdf/SIGNALIZER-User-Manual-<code>.pdf` with Microsoft Edge in headless mode (set
`EDGE` to use another Edge path). `Manual/SIGNALIZER-User-Manual.pdf` is the English PDF
embedded in the plugin. The PDFs and figures in `Manual/images/` are checked in, so a normal
build does not need Windows or Edge.

To regenerate the figures after a UI change, configure with
`-DSIGNALIZER_BUILD_MANUALSHOTS=ON`, build the target `SIGNALIZER_ManualShots`, and run
`SIGNALIZER_ManualShots.exe` from the repository root.

## Repository layout

```
Source/               plugin processor, editor, DSP and GUI sources
Tests/                DSP self-test, processBlock level test, manual screenshot tool
Manual/               manual HTML sources, figures, PDFs and build script
installer/            Windows installer script and macOS package builder
CMakeLists.txt        build configuration (JUCE via CMake)
LICENSE               GNU General Public License v3.0
LOGO - SIGNALIZER.png logo used by the editor and the manual
```

## License

SIGNALIZER is free software: you can redistribute it and/or modify it under the terms of the
GNU General Public License as published by the Free Software Foundation, either version 3 of
the License, or (at your option) any later version (SPDX: `GPL-3.0-or-later`). See
[LICENSE](LICENSE) for the full text.

SIGNALIZER is built with [JUCE](https://juce.com/) 8.0.9, used under the GPLv3.

Copyright (C) 2026 PHITUNE.

SIGNALIZER is an idea by PHITUNE, written and programmed with FreeBuff and Gemini 4
Hydrogen.
