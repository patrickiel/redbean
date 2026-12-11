#!/usr/bin/env bash
# Prints the release notes of one version: its section of CHANGELOG.md, then the notes every release carries.
#   plugin/release-notes.sh 1.2.3
# Fails when the changelog has no section "## 1.2.3 ...".
set -euo pipefail

version=${1:?usage: release-notes.sh <version>}
root=$(cd "$(dirname "$0")/.." && pwd)

notes=$(awk -v v="$version" '/^## / { on = ($2 == v); next } on' "$root/CHANGELOG.md")
if [ -z "$(printf '%s' "$notes" | tr -d '[:space:]')" ]; then
	echo "CHANGELOG.md has no section for $version" >&2
	exit 1
fi

printf '%s\n' "$notes"
cat <<'NOTES'

---

**Before you start:** Redbean contains no firmware. You add the PODxt update file yourself; the README in the download explains how.

Free software under the GNU AGPL, version 3, with no warranty. The licences of all parts are in the `licenses` folder of each download.

Line 6, POD and PODxt are trademarks of Yamaha Guitar Group, Inc. Redbean is an independent project, not affiliated with or endorsed by Yamaha Guitar Group or Line 6.
NOTES
