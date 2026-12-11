# Changelog

What changed for people who use Redbean, newest first. Each release has one section, `## <version> (<date>)`;
its text becomes the release notes.

## 0.0.1 (2026-12-11)

- First release, a proof of concept. Redbean runs the PODxt's own firmware, version 3.01, so the sound is the unit's. It comes as a VST3 plugin for Windows, macOS and Linux, an Audio Unit on macOS, and a standalone app.
- Add the firmware update file once, by clicking the unit's display or dropping the file on the window. Every instance finds it from then on. Until then, a simple stand-in amp plays.
- The front panel works as on the unit. The eight amp knobs, the pedals, the effect switches and tap tempo are host parameters you can automate, and MIDI from your host reaches the unit.
- Presets you save on the unit are kept, in every project and every new instance.
- Limits: one instance takes a large share of one CPU core. Model packs, the USB audio and the foot controller are not supported.
