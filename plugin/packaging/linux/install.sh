#!/bin/sh
# Installs Redbean for your user, no root needed:
#   ./install.sh              the VST3 to ~/.vst3, the app to ~/.local/bin/redbean, with a menu entry
#   ./install.sh --uninstall  removes all of it (your firmware and presets in ~/.config/Redbean stay)
# Run it from the unpacked download.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
vst3=$HOME/.vst3
bin=$HOME/.local/bin
share=${XDG_DATA_HOME:-$HOME/.local/share}
docs=$share/redbean
desktop=$share/applications/redbean.desktop
icons=$share/icons/hicolor

if [ "${1:-}" = "--uninstall" ]; then
	rm -rf "$vst3/Redbean.vst3" "$bin/redbean" "$docs" "$desktop" "$icons/scalable/apps/redbean.svg" "$icons/256x256/apps/redbean.png"
	echo "Redbean is removed. Your firmware and presets are still in ~/.config/Redbean."
	exit 0
fi

if [ ! -d "$here/Redbean.vst3" ] || [ ! -f "$here/Redbean" ]; then
	echo "Run this from the unpacked Redbean download: Redbean.vst3 and Redbean must be next to it." >&2
	exit 1
fi

mkdir -p "$vst3" "$bin" "$docs" "$(dirname "$desktop")"
rm -rf "$vst3/Redbean.vst3"
cp -R "$here/Redbean.vst3" "$vst3/"
cp "$here/Redbean" "$bin/redbean"
chmod +x "$bin/redbean"
cp -R "$here/README.md" "$here/licenses" "$docs/"
mkdir -p "$icons/scalable/apps" "$icons/256x256/apps"
cp "$here/icons/redbean.svg" "$icons/scalable/apps/"
cp "$here/icons/redbean.png" "$icons/256x256/apps/"
# where there is an icon cache already, bring it up to date, so the menu shows the icon at once
if [ -f "$icons/icon-theme.cache" ]; then gtk-update-icon-cache -q -t "$icons" 2> /dev/null || true; fi

cat > "$desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Redbean
Comment=Runs the PODxt's own firmware
Exec=$bin/redbean
Icon=redbean
StartupWMClass=Redbean
Terminal=false
Categories=AudioVideo;Audio;
EOF

echo "Redbean is installed:"
echo "  VST3 plugin    $vst3/Redbean.vst3"
echo "  app            $bin/redbean, and in your applications menu"

# the face is drawn by WebKitGTK, which the plugin loads when its window opens
if ! /sbin/ldconfig -p 2> /dev/null | grep -q 'libwebkit2gtk-4\.1\.so\.0'; then
	echo
	echo "WebKitGTK 4.1 seems to be missing: the plugin's window stays empty without it. Install it with"
	echo "  Debian, Ubuntu:  sudo apt install libwebkit2gtk-4.1-0"
	echo "  Fedora:          sudo dnf install webkit2gtk4.1"
	echo "  Arch:            sudo pacman -S webkit2gtk-4.1"
fi
