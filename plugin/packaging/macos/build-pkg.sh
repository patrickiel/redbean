#!/usr/bin/env bash
# Builds the macOS installer, one .pkg with the VST3, the Audio Unit and the standalone app:
#   plugin/packaging/macos/build-pkg.sh <folder with the built files> <version> <out.pkg>
# The folder is what build.yml collects: Redbean.vst3, Redbean.component, Redbean.app, README.md, licenses/.
#
# Without a paid Apple developer certificate the .pkg cannot be signed or notarized, so macOS blocks it once
# (System Settings, Privacy & Security, Open Anyway). What it installs is not quarantined, so the plugins and the
# app need no further step. The bundles themselves carry JUCE's ad-hoc signature, which Apple Silicon requires.
set -euo pipefail

src=${1:?usage: build-pkg.sh <folder> <version> <out.pkg>}
version=${2:?usage: build-pkg.sh <folder> <version> <out.pkg>}
out=${3:?usage: build-pkg.sh <folder> <version> <out.pkg>}
here=$(cd "$(dirname "$0")" && pwd)
id=io.github.patrickiel.redbean

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/pkgs" "$work/resources"

# one component package: <name> <where it goes> <what> [scripts folder]
component() {
	local name=$1 dest=$2 what=$3 scripts=${4:-}
	local root=$work/root-$name
	mkdir -p "$root$dest"
	cp -R "$src/$what" "$root$dest/"
	# A bundle is "relocatable" by default: Installer would then update a copy with the same identifier wherever it
	# finds one (a build folder, the Downloads folder) instead of installing to $dest. Turn that off.
	pkgbuild --analyze --root "$root" "$work/$name.plist" > /dev/null
	local i=0
	while /usr/libexec/PlistBuddy -c "Print :$i" "$work/$name.plist" > /dev/null 2>&1; do
		# not every bundle gets the key (a VST3 doesn't): delete it where it is, add it as false
		/usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$work/$name.plist" > /dev/null 2>&1 || true
		/usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$work/$name.plist"
		i=$((i + 1))
	done
	local opts=()
	if [ -n "$scripts" ]; then opts+=(--scripts "$scripts"); fi
	pkgbuild --root "$root" --component-plist "$work/$name.plist" --identifier "$id.$name" --version "$version" \
		--install-location / ${opts[@]+"${opts[@]}"} "$work/pkgs/$name.pkg"    # macOS's bash 3.2: an empty array is "unbound"
}

# the Audio Unit: tell the system's registrar to look again, so that Logic and GarageBand see it at their next start
mkdir -p "$work/scripts-au"
cat > "$work/scripts-au/postinstall" <<'EOF'
#!/bin/sh
killall -9 AudioComponentRegistrar 2> /dev/null || true
exit 0
EOF
chmod +x "$work/scripts-au/postinstall"

component vst3 /Library/Audio/Plug-Ins/VST3 Redbean.vst3
component au /Library/Audio/Plug-Ins/Components Redbean.component "$work/scripts-au"
component app /Applications Redbean.app

# the licences and the README go with every install, whichever parts are chosen
mkdir -p "$work/root-docs/Library/Application Support/Redbean"
cp -R "$src/README.md" "$src/licenses" "$work/root-docs/Library/Application Support/Redbean/"
pkgbuild --root "$work/root-docs" --identifier "$id.docs" --version "$version" --install-location / "$work/pkgs/docs.pkg"

cp "$here/welcome.html" "$here/conclusion.html" "$work/resources/"

cat > "$work/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
	<title>Redbean $version</title>
	<welcome file="welcome.html" mime-type="text/html"/>
	<conclusion file="conclusion.html" mime-type="text/html"/>
	<options customize="allow" require-scripts="false" hostArchitectures="arm64,x86_64"/>
	<domains enable_localSystem="true"/>
	<allowed-os-versions><os-version min="10.15"/></allowed-os-versions>
	<choices-outline>
		<line choice="vst3"/>
		<line choice="au"/>
		<line choice="app"/>
		<line choice="docs"/>
	</choices-outline>
	<choice id="vst3" title="VST3 plugin" description="For DAWs that load VST3 plugins (Ableton Live, Cubase, Reaper, Bitwig, Studio One). Goes to /Library/Audio/Plug-Ins/VST3.">
		<pkg-ref id="$id.vst3"/>
	</choice>
	<choice id="au" title="Audio Unit" description="For Logic and GarageBand. Goes to /Library/Audio/Plug-Ins/Components.">
		<pkg-ref id="$id.au"/>
	</choice>
	<choice id="app" title="Standalone app" description="Redbean on its own, without a DAW. Goes to /Applications.">
		<pkg-ref id="$id.app"/>
	</choice>
	<choice id="docs" title="Licences" description="The README and the licences of all parts. Go to /Library/Application Support/Redbean." enabled="false" visible="false">
		<pkg-ref id="$id.docs"/>
	</choice>
	<pkg-ref id="$id.vst3" version="$version">vst3.pkg</pkg-ref>
	<pkg-ref id="$id.au" version="$version">au.pkg</pkg-ref>
	<pkg-ref id="$id.app" version="$version">app.pkg</pkg-ref>
	<pkg-ref id="$id.docs" version="$version">docs.pkg</pkg-ref>
</installer-gui-script>
EOF

productbuild --distribution "$work/distribution.xml" --package-path "$work/pkgs" --resources "$work/resources" "$out"
echo "installer: $out"
