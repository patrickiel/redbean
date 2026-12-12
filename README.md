# Redbean

An audio plugin (VST3, Audio Unit on macOS, and standalone app) that runs the original firmware of the Line 6 PODxt guitar amp modeler: the 8051 host that drives the front panel, LCD and MIDI, and the Analog Devices SHARC DSP that makes the sound. It doesn't model the sound; it runs the unit's own program, so the sound is the unit's.

You supply the firmware: the PODxt update file as Line 6 distributes it (see [Getting the firmware](#getting-the-firmware)). The plugin contains none.

<p>
  <img src="ui/preview.png" alt="The PODxt face" width="70%">
</p>

## What it needs

- **Windows** 10 or 11, 64-bit. Nothing else has to be installed.
- **macOS** 10.15 or later, on Apple Silicon or Intel.
- **Linux** on x86-64 with glibc 2.35 or later: Ubuntu 22.04, Debian 12, Fedora 36 or anything newer.
- A host that loads VST3 plugins or, on macOS, Audio Units (Logic, GarageBand), or the standalone app.

The unit's face is drawn by the system's web view: WebView2 on Windows (part of Windows 11, and on nearly every Windows 10; the installer downloads and installs it from Microsoft where it is missing), WebKitGTK on Linux (`libwebkit2gtk-4.1`).

Builds for all three systems come from the repository's GitHub Actions; you can also build it yourself (see [Building](#building)).

## Getting the firmware

Download the latest PODxt firmware, 3.01, from Line 6. You need a Line 6 account, which is free.

1. Open the download link: <https://line6.com/software/readeula.html?rid=1223>.
2. If you aren't signed in, Line 6 asks you to sign in or create an account, then takes you on to the download.
3. Accept Line 6's license agreement. The download is `PODxt_3_01.xtf`, about 385 KB.

Use this file as it is: don't unpack or rename it. Use firmware 3.01 only; older versions aren't known to run. The firmware is Line 6's software, under the license agreement you accept when you download it: don't share the file. See [Legal](#legal).

## Using it

1. **Install.** Download the installer for your system from the [latest release](https://github.com/patrickiel/redbean/releases/latest). It installs the plugin where every host looks for it, and the standalone app:

   | System | Installer | Installs |
   |---|---|---|
   | Windows | `Redbean-…-Windows-Setup.exe` | VST3 to `C:\Program Files\Common Files\VST3`, the app to the Start menu |
   | macOS | `Redbean-…-macOS.pkg` | VST3 and Audio Unit to `/Library/Audio/Plug-Ins`, the app to Applications |
   | Debian, Ubuntu | `Redbean-…-Linux.deb` | VST3 to `/usr/lib/vst3`, the app to the applications menu (`redbean`) |

   Redbean isn't signed with a paid certificate, so the system asks once before it runs the installer:
   - **Windows:** SmartScreen says *Windows protected your PC*. Click *More info*, then *Run anyway*.
   - **macOS:** macOS says it can't verify the installer. Click *Done*, open *System Settings → Privacy & Security*, scroll down and click *Open Anyway* next to the Redbean message. What the installer puts in place then runs without further questions.
   - **Debian, Ubuntu:** install the package from the Terminal, which also installs what it needs: `sudo apt install ./Redbean-*-Linux.deb`.

   Your host finds the plugin the next time it starts or scans for plugins.

   **Without an installer.** Each release also has a zip per system with everything in it. The standalone app runs straight from the unpacked folder, or copy the plugin yourself:
   - Windows: `Redbean.vst3` to `C:\Program Files\Common Files\VST3`.
   - macOS: `Redbean.vst3` to `~/Library/Audio/Plug-Ins/VST3`, `Redbean.component` (for Logic and GarageBand) to `~/Library/Audio/Plug-Ins/Components`. macOS blocks what was unpacked from a download; allow it once in the Terminal, for each of them and for `Redbean.app`:

     ```
     xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Redbean.vst3
     ```
   - Linux, any distribution: run `./install.sh` in the unpacked folder. It installs for your user alone, without root: the VST3 to `~/.vst3`, the app to `~/.local/bin/redbean` with a menu entry. `./install.sh --uninstall` removes it again. The plugin needs WebKitGTK 4.1 (`libwebkit2gtk-4.1`); the script says so when it's missing.
2. **Add your firmware.** Click the unit's display, or drop the file on the plugin's window.
   - It takes `PODxt_3_01.xtf`, the update file you download from Line 6 (see [Getting the firmware](#getting-the-firmware)), or the 1 MB flash image unpacked from it.
   - You only do this once. The plugin unpacks the flash image and keeps it in its app data folder, where every instance finds it again:
     - Linux: `~/.config/Redbean/flash.bin`
     - Windows: `%APPDATA%\Redbean\flash.bin`
     - macOS: `~/Library/Redbean/flash.bin`
   - Until a firmware is installed, a simple stand-in amp plays.
3. **Play.** Everything works as on the unit:
   - The amp knobs (Drive, Bass, Middle, Treble, Presence, Channel Volume, Reverb, Output): drag up and down, Shift for fine control, double-click for the middle position. The mouse wheel and the arrow keys work too.
   - The encoders (amp models, effects, effect tweak, the select knob), the buttons and the soft keys under the display do what they do on the hardware: the firmware reads them and answers on its LCD.
   - **Knobs follow presets** (top bar): when on, the knobs turn to the settings of each preset and amp model the unit loads, as on the real unit. When off, they stay where you put them.
   - The amp knobs are host parameters, so they can be automated. They reach the firmware as the MIDI controllers the unit answers to.
   - MIDI from the host goes to the unit's MIDI in: program changes and controllers work as described in the PODxt manual.
   - The guitar input is mono: a stereo input is summed. The output is stereo.

**The standalone app** picks its audio interface, input, output, sample rate and buffer size under *Options → Audio/MIDI Settings*, at the top left of its window. On Windows the device types are Windows Audio, DirectSound and ASIO; choose ASIO for your interface's own driver and the lowest latency. ASIO lists only the drivers installed on the system, such as your interface maker's or ASIO4ALL. On macOS, Core Audio already has low latency. On Linux the types are ALSA and JACK; choose JACK for low latency. On a system with PipeWire (Ubuntu 22.10 and later, Fedora 34 and later) JACK works once its JACK layer is installed, `pipewire-jack` on Debian and Ubuntu. ALSA works without it, but takes the interface for itself.

Presets you save on the unit are kept. The plugin writes the unit's flash back to `flash.bin` a moment after the firmware has finished writing, so they are there in every project and every new instance.

A project saves the knobs and the *Knobs follow presets* setting. It never contains the firmware.

## Updates

Redbean tells you when a newer version is out: *Update: x.y.z* appears in the top bar. Click it to open the release page in your browser, and download and install it as the first time. Click × to skip that version; you hear about the next one. Nothing is downloaded or installed by itself.

To find out, Redbean asks GitHub for the latest release, at most once a day and only while its window is open. The request contains nothing but the installed version. What it found is kept in `update.json`, next to `flash.bin`. To turn the check off, put `"check": false` in that file, for example `{ "check": false }`. On Linux the check needs libcurl, which nearly every system has; without it there is no check.

## Limits

- One instance runs two emulated processors in real time, a large share of one CPU core.
- The unit runs at its own rate, 39062.5 Hz; the plugin resamples to and from the host's rate. Latency is about 2 ms at 48 kHz, reported to the host.
- Only firmware 3.01 is known to run. Model packs (FX Junkie, Metal Shop, Bass Expansion and others) are not supported.
- The USB audio and the FBV foot controller are not emulated.

## Building

Requirements: CMake ≥ 3.22, a C++20 compiler (GCC 11, Clang 14, Xcode 15 or Visual Studio 2022), on Linux the WebKitGTK 4.1, GTK 3, libcurl and JACK development packages (`libjack-jackd2-dev`), and on Windows the WebView2 SDK (NuGet package `Microsoft.Web.WebView2`).

```
git clone --depth 1 --branch 8.0.15 https://github.com/juce-framework/JUCE third_party/JUCE8
git -C third_party/JUCE8 apply ../../plugin/patches/juce8-linux-webview.patch
cmake -S plugin -B plugin/build -DCMAKE_BUILD_TYPE=Release
cmake --build plugin/build --target Redbean_All -j8
```

The results are in `plugin/build/Redbean_artefacts/Release/`: the VST3 and the standalone app, and on macOS the Audio Unit as well. On macOS, add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"` to the first `cmake` for one binary that runs on Apple Silicon and Intel.

`.github/workflows/build.yml` builds all three systems on every push and checks that the binaries need no more than [What it needs](#what-it-needs) says. It also builds the installers from `plugin/packaging/` (Inno Setup on Windows, `pkgbuild` on macOS, `dpkg-deb` on Linux), installs each one on its runner to check where the files go, and on macOS runs `auval` on the installed Audio Unit. A tag `vX.Y.Z` runs `release.yml`, which builds the same and creates a draft release from the matching section of `CHANGELOG.md`.

The app icon is `plugin/resources/icon.svg`. After changing it, run `tools/build_icon.sh` (it needs Chrome or Chromium) and commit the PNGs and the `.ico` it writes next to it.

After changing the face, rebuild `ui/index.html` from `ui/index.src.html` and `ui/desk.src.html` with `tools/build_ui.py`. Open `ui/index.html?demo` in a browser to preview it with a stand-in for the firmware.

### Development tools

The command-line tools in `sim/` (boot traces, WAV renders, tests) and the notes in `re/NOTES.md` work on files made from your own update file:

```
tools/setup_firmware.py path/to/PODxt_3_01.xtf
```

It writes `firmware/extracted/20_data.raw` (the flash image), `re/host8051.bin` (the 8051 program) and `re/host8051.asm` (its disassembly). All of them are ignored by git and must never be committed.

## Layout

| Path | Contents |
|---|---|
| `sim/` | The unit: 8051 core (`mcs51`), SHARC core (`sharc/`, from MAME), the DSP board (`poddsp`) and the whole unit (`podmachine`), plus command-line tools. |
| `plugin/` | The JUCE plugin: audio, resampling, firmware loading and the WebView editor. |
| `ui/` | The editor page, shown in the WebView. `index.html` is built from the `.src.html` files. |
| `tools/` | Firmware setup, the 8051 disassembler and the UI build. |
| `re/` | Notes on the hardware and firmware. |

## Legal

- **License:** Copyright © 2026 Patrick Demichiel. Free software under the GNU Affero General Public License, version 3 ([LICENSE](LICENSE)). There is no warranty.
- **Third-party components:** listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md). The changes made to MAME's SHARC core are in `sim/sharc/`, the change to JUCE in `plugin/patches/`. If you pass a binary on, include its `licenses` folder; `plugin/collect-licenses.sh <folder>` creates it.
- **Firmware:** none is included, and the plugin downloads none. The firmware is © Line 6 and stays under Line 6's license terms. You download it yourself from Line 6 and accept their license agreement there; this project only links to Line 6's own download page and grants no rights to the firmware. Making sure your use complies with Line 6's terms is up to you. Use only an update file you are entitled to, and don't redistribute it.
- **Trademarks:** Line 6, POD and PODxt are trademarks of Yamaha Guitar Group, Inc., named here only to say which firmware the plugin runs. Redbean is an independent project, not affiliated with, endorsed or sponsored by Yamaha Guitar Group or Line 6. VST is a registered trademark of Steinberg Media Technologies GmbH.
