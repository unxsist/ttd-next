#!/usr/bin/env bash
# Publishes the packaged Windows build that is on the build PC (C:\Games\Waybill) as a GitHub
# pre-release of this repository. No CI: it zips what tools/buildpc/ue-package.sh last staged.
#
#   tools/release/windows.sh <tag> [commit] [title]
#
#   <tag>     the release tag, e.g. v0.2.0-m2 (must not exist yet)
#   [commit]  the commit the package was built from (default: HEAD). It must be pushed.
#   [title]   release title (default: "<tag> for Windows (<date>)")
#
# What it does: copies the build on the build PC without debug symbols and Saved folders, adds
# tools/release/README.txt, zips it there, pulls the zip here, creates the release with
# tools/release/notes.md and deletes the local zip. Edit README.txt and notes.md first: their
# "known problems" lists describe the build of 13 November 2026.
# GitHub allows 2 GiB per release file; the script stops if the zip is larger.
set -euo pipefail
cd "$(dirname "$0")/../.."
tag="${1:?tag}"; commit="${2:-HEAD}"; here="tools/release"
sha=$(git rev-parse "$commit"); short=$(git rev-parse --short "$commit")
git branch -r --contains "$sha" | grep -q . || { echo "commit $short is not pushed: git push first"; exit 1; }
when=$(LC_ALL=C date '+%-d %B %Y'); title="${3:-$tag for Windows ($when)}"
zip="Waybill-win64-${tag}.zip"; tmp=$(mktemp -d)
sed -e "s/{{DATE}}/$when/" -e "s/{{COMMIT}}/$short/" "$here/README.txt" > "$tmp/README.txt"
scp -q "$tmp/README.txt" "buildpc:C:/ttd/release_readme.txt"
tools/buildpc/brun.sh "
\$stage = 'C:\\ttd\\release\\Waybill'
if (Test-Path C:\\ttd\\release) { Remove-Item C:\\ttd\\release -Recurse -Force }
New-Item -ItemType Directory -Force \$stage | Out-Null
robocopy C:\\Games\\Waybill\\Windows \$stage /E /XF *.pdb /XD Saved /NFL /NDL /NJH /NJS /NP /MT:8 | Out-Null
if (-not (Test-Path \"\$stage\\Waybill.exe\")) { throw 'no packaged build in C:\\Games\\Waybill\\Windows: run tools/buildpc/ue-package.sh' }
Move-Item C:\\ttd\\release_readme.txt \"\$stage\\README.txt\" -Force
Set-Location C:\\ttd\\release
& tar.exe -a -c -f '$zip' Waybill
if (\$LASTEXITCODE -ne 0) { throw 'zip failed' }
'zipped ' + [math]::Round((Get-Item '$zip').Length / 1MB) + ' MB'
"
scp -q "buildpc:C:/ttd/release/$zip" "$tmp/$zip"
bytes=$(stat -c %s "$tmp/$zip")
[[ $bytes -lt 2147483648 ]] || { echo "the zip is $bytes bytes, over GitHub's 2 GiB per file: split it"; exit 1; }
sum=$(sha256sum "$tmp/$zip" | cut -c1-64); size=$(numfmt --to=si --suffix=B --format='%.1f' "$bytes")
sed -e "s/{{DATE}}/$when/" -e "s/{{COMMIT}}/$short/" -e "s/{{SHA256}}/$sum/" -e "s/{{ZIP}}/$zip/" -e "s/{{SIZE}}/$size/" "$here/notes.md" > "$tmp/notes.md"
gh release create "$tag" "$tmp/$zip" --target "$sha" --prerelease --title "$title" --notes-file "$tmp/notes.md"
rm -rf "$tmp"
