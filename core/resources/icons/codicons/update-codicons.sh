#!/usr/bin/env bash
# Re-vendor the codicon SVG sources and regenerate codicons.qrc.
#
# Usage: update-codicons.sh [ref]     # ref = branch, tag or commit (default: main)
#
# Fetches the upstream archive (~0.8 MB), replaces the vendored SVGs and licenses, and
# rewrites core/resources/codicons.qrc. Update the commit/version row in README.md afterwards.

set -euo pipefail

ref="${1:-main}"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
resources="$(cd "${here}/../.." && pwd)"
qrc="${resources}/codicons.qrc"

tmp="$(mktemp -d)"
trap 'rm -rf "${tmp}"' EXIT

echo "Fetching microsoft/vscode-codicons@${ref} ..."
curl -fsSL -o "${tmp}/codicons.zip" "https://codeload.github.com/microsoft/vscode-codicons/zip/${ref}"

python3 - "${tmp}" "${here}" <<'PY'
import os
import sys
import zipfile

tmp, dest = sys.argv[1], sys.argv[2]
archive = os.path.join(tmp, "codicons.zip")

with zipfile.ZipFile(archive) as z:
    names = z.namelist()
    root = next(n.split("/")[0] for n in names if "/src/icons/" in n)
    icons = sorted(n for n in names if "/src/icons/" in n and n.endswith(".svg"))
    if not icons:
        sys.exit("no SVGs found in the upstream archive")

    for name in os.listdir(dest):
        if name.endswith(".svg"):
            os.remove(os.path.join(dest, name))

    for name in icons:
        with open(os.path.join(dest, name.rsplit("/", 1)[1]), "wb") as out:
            out.write(z.read(name))

    for license_name in ("LICENSE", "LICENSE-CODE"):
        with open(os.path.join(dest, license_name), "wb") as out:
            out.write(z.read(f"{root}/{license_name}"))

print(f"vendored {len(icons)} SVGs")
PY

mapfile -t svgs < <(cd "${here}" && printf '%s\n' *.svg | LC_ALL=C sort)

{
    echo '<RCC>'
    echo '    <qresource prefix="/gusu">'
    for svg in "${svgs[@]}"; do
        echo "        <file>icons/codicons/${svg}</file>"
    done
    echo '    </qresource>'
    echo '</RCC>'
} > "${qrc}"

echo "wrote ${qrc} (${#svgs[@]} entries)"
echo "Remember to update the commit/version row in ${here}/README.md."
