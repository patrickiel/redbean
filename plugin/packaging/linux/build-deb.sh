#!/usr/bin/env bash
# Builds the Debian/Ubuntu package:
#   plugin/packaging/linux/build-deb.sh <folder with the built files> <version> <out.deb>
# The folder is what build.yml collects: Redbean.vst3, Redbean, README.md, licenses/, icons/.
# `sudo apt install ./Redbean-…deb` installs it together with what it needs (WebKitGTK and the rest).
set -euo pipefail

src=${1:?usage: build-deb.sh <folder> <version> <out.deb>}
version=${2:?usage: build-deb.sh <folder> <version> <out.deb>}
out=${3:?usage: build-deb.sh <folder> <version> <out.deb>}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
root=$work/redbean

mkdir -p "$root/DEBIAN" "$root/usr/lib/vst3" "$root/usr/bin" "$root/usr/share/applications" "$root/usr/share/doc/redbean"
cp -R "$src/Redbean.vst3" "$root/usr/lib/vst3/"
install -m 755 "$src/Redbean" "$root/usr/bin/redbean"
cp -R "$src/README.md" "$src/licenses" "$root/usr/share/doc/redbean/"
cp "$src/licenses/LICENSE" "$root/usr/share/doc/redbean/copyright"
install -D -m 644 "$src/icons/redbean.svg" "$root/usr/share/icons/hicolor/scalable/apps/redbean.svg"
install -D -m 644 "$src/icons/redbean.png" "$root/usr/share/icons/hicolor/256x256/apps/redbean.png"

cat > "$root/usr/share/applications/redbean.desktop" <<'EOF'
[Desktop Entry]
Type=Application
Name=Redbean
Comment=Runs the PODxt's own firmware
Exec=redbean
Icon=redbean
StartupWMClass=Redbean
Terminal=false
Categories=AudioVideo;Audio;
EOF

# what the binaries link (objdump) and what JUCE loads by name when a window opens: X11 and the WebView; libcurl only for the update check,
# which is skipped without it; JACK only for the standalone app, which lists no JACK devices without it
size=$(du -sk --exclude=DEBIAN "$root" | cut -f1)
cat > "$root/DEBIAN/control" <<EOF
Package: redbean
Version: $version
Architecture: amd64
Maintainer: patrickiel <patrickiel@users.noreply.github.com>
Installed-Size: $size
Depends: libc6 (>= 2.35), libstdc++6, libgcc-s1, libasound2 | libasound2t64, libfreetype6, libfontconfig1, libx11-6, libxext6, libxcursor1, libxinerama1, libxrandr2, libwebkit2gtk-4.1-0, libgtk-3-0 | libgtk-3-0t64
Recommends: libcurl4 | libcurl4t64 | libcurl3-gnutls
Suggests: pipewire-jack | libjack-jackd2-0 | libjack0
Section: sound
Priority: optional
Homepage: https://github.com/patrickiel/redbean
Description: runs the PODxt's own firmware as a VST3 plugin and standalone app
 Redbean emulates the PODxt guitar amp modeler's 8051 host and SHARC DSP and
 runs the unit's own firmware, so the sound is the unit's. It contains no
 firmware: you add the PODxt update file yourself, once.
 .
 The VST3 plugin goes to /usr/lib/vst3, the app to /usr/bin/redbean.
EOF

chmod -R u+rwX,go+rX,go-w "$root"
dpkg-deb --root-owner-group --build "$root" "$out"
echo "package: $out"
