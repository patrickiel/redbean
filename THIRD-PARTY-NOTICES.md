# Third-party components

Redbean's own code is licensed under the GNU Affero General Public License, version 3 (`LICENSE`).
A built plugin also contains the components below.

Every binary download carries a `licenses/` folder with the full licence text of each component.
`plugin/collect-licenses.sh` fills that folder from the checked-out sources.

**No Line 6 firmware is part of Redbean** or of any component listed here. The plugin runs the firmware from the
update file you provide; that file stays under Line 6's licence terms.

## Linked into the plugin

| Component | Version | Licence | Source |
|---|---|---|---|
| JUCE framework, with the change in `plugin/patches/` | 8.0.15 | AGPL-3.0 | https://github.com/juce-framework/JUCE |
| MAME ADSP-2106x (SHARC) interpreter and disassembler, with changes (`sim/sharc/`) | as of 2026 | BSD-3-Clause, © Ville Linde (`sim/sharc/LICENSE-MAME.txt`) | https://github.com/mamedev/mame |
| VST 3 SDK (bundled with JUCE) | as bundled | MIT, © Steinberg Media Technologies GmbH | https://github.com/steinbergmedia/vst3sdk |
| ASIO SDK header `iasiodrv.h` (bundled with JUCE; ASIO is used on Windows only) | as bundled | GPL-3.0 (the GPL option of its dual licence), © Steinberg Media Technologies GmbH | https://github.com/steinbergmedia/asiosdk |
| Audio Unit SDK (bundled with JUCE; macOS builds only) | as bundled | Apache-2.0, © Apple Inc. | https://github.com/apple/AudioUnitSDK |
| HarfBuzz (bundled with JUCE) | as bundled | Old MIT | https://github.com/harfbuzz/harfbuzz |
| SheenBidi (bundled with JUCE) | as bundled | Apache-2.0 | https://github.com/Tehreer/SheenBidi |
| libpng (bundled with JUCE) | as bundled | libpng / zlib | http://www.libpng.org |
| IJG JPEG library (bundled with JUCE) | as bundled | Independent JPEG Group licence | https://www.ijg.org |
| zlib (bundled with JUCE) | as bundled | zlib | https://zlib.net |
| FLAC (bundled with JUCE) | as bundled | BSD-3-Clause, © Xiph.Org Foundation | https://xiph.org/flac |
| Ogg Vorbis (bundled with JUCE) | as bundled | BSD-3-Clause, © Xiph.Org Foundation | https://xiph.org/vorbis |
| Microsoft WebView2 loader (Windows builds only) | as used by JUCE | Microsoft WebView2 SDK licence | https://www.nuget.org/packages/Microsoft.Web.WebView2 |
| X11 misc-fixed 6x10 and 4x6 bitmap fonts (embedded in `ui/index.html` for the LCD) | as installed | Public domain | https://gitlab.freedesktop.org/xorg/font/misc-misc |

This software is based in part on the work of the Independent JPEG Group.

## Used at run time, not included

- **Linux:** the system's WebKitGTK 4.1 and GTK 3 libraries (LGPL).
- **macOS:** the system's WebKit framework.
- **Windows:** the Microsoft Edge WebView2 runtime.
- **All:** your own PODxt firmware update file (Line 6).

## Trademarks

Line 6, POD and PODxt are trademarks of Yamaha Guitar Group, Inc. Redbean is an independent project, not
affiliated with, endorsed or sponsored by Line 6 or Yamaha Guitar Group; their names are used only to say which
hardware's firmware it runs.

VST and ASIO are registered trademarks of Steinberg Media Technologies GmbH.
