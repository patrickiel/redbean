# Changelog

What changed for people who use Redbean, newest first. Each release has one section, `## <version> (<date>)`;
its text becomes the release notes.

## 0.1.0 (2026-12-12)

- The standalone app on Windows can now use ASIO: choose it under *Options → Audio/MIDI Settings* for your audio interface's own driver and the lowest latency. It lists the ASIO drivers installed on your system, such as your interface maker's or ASIO4ALL.
- The standalone app on Linux can now use JACK for low latency. On systems with PipeWire, install its JACK layer (`pipewire-jack` on Debian and Ubuntu) and choose JACK in the audio settings.
- The plugin in your DAW is unchanged: there your DAW's audio settings decide the latency.

## 0.0.2 (2026-12-12)

- Installers: a setup program for Windows, an installer package for macOS and a `.deb` for Debian and Ubuntu put the plugin where your DAW finds it and the app in your menu. The zips are still there, to copy by hand or run in place; on other Linux systems, `install.sh` from the zip installs it for you.
- On macOS you now allow the installer once, in System Settings (Privacy & Security, Open Anyway), and that's all. The Terminal command is only needed for the zip.
- On Windows, the installer adds Microsoft Edge WebView2, which draws Redbean's window, where it is missing.
- Redbean tells you when a newer version is out: *Update* in the top bar opens its release page, × skips that version. Nothing is downloaded or installed by itself. It asks GitHub at most once a day, only while a Redbean window is open; the README says how to turn it off.
- Redbean has its own icon.

## 0.0.1 (2026-12-11)

- First release, a proof of concept. Redbean runs the PODxt's own firmware, version 3.01, so the sound is the unit's. It comes as a VST3 plugin for Windows, macOS and Linux, an Audio Unit on macOS, and a standalone app.
- Add the firmware update file once, by clicking the unit's display or dropping the file on the window. Every instance finds it from then on. Until then, a simple stand-in amp plays.
- The front panel works as on the unit. The eight amp knobs, the pedals, the effect switches and tap tempo are host parameters you can automate, and MIDI from your host reaches the unit.
- Presets you save on the unit are kept, in every project and every new instance.
- Limits: one instance takes a large share of one CPU core. Model packs, the USB audio and the foot controller are not supported.
