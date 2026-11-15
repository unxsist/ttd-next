#!/usr/bin/env bash
# Publishes the packaged Windows build that is on the build PC (C:\Games\Waybill) as a GitHub
# pre-release of this repository. No CI: it zips what tools/buildpc/ue-package.sh last staged.
#
#   tools/release/windows.sh <tag> [commit] [title]
# tools/release/windows.sh --dry <tag> [commit] zips on the build PC and reports the files and sizes, publishes nothing
#   (RELEASE_GAME_DIR=C:/Games/WaybillTest zips a test package instead of the released folder, for a dry run)
#
#   <tag>     the release tag, e.g. v0.2.0-m2 (must not exist yet)
#   [commit]  the commit the package was built from (default: HEAD). It must be pushed.
#   [title]   release title (default: "<tag> for Windows (<date>)")
#
# What it does: copies the build on the build PC without debug symbols and Saved folders, adds
# tools/release/README.txt, zips it there, pulls the zip(s) here, creates the release with
# tools/release/notes.md and deletes the local zips. Edit README.txt and notes.md first.
#
# GitHub allows 2 GiB per release file. When the build is larger it goes out as several zips
# (Waybill-win64-<tag>-part1of2.zip, ...), each at most 1.9 GB, that all unzip into the same
# folder with Windows' own "Extract All": the files are spread over the zips whole, no file is
# cut in two (the content archive itself is written in parts of at most 1,536 MB:
# MaxIoStorePartitionSizeMB in game/Config/DefaultGame.ini). README.txt is in the first zip only.
set -euo pipefail
cd "$(dirname "$0")/../.."
dry=0; [[ "${1:-}" == --dry ]] && { dry=1; shift; }
tag="${1:?tag}"; commit="${2:-HEAD}"; here="tools/release"
sha=$(git rev-parse "$commit"); short=$(git rev-parse --short "$commit")
if [[ $dry == 0 ]]; then git branch -r --contains "$sha" | grep -q . || { echo "commit $short is not pushed: git push first"; exit 1; }; fi
when=$(LC_ALL=C date '+%-d %B %Y'); title="${3:-$tag for Windows ($when)}"
gamewin="$(echo "${RELEASE_GAME_DIR:-C:/Games/Waybill}" | tr '/' '\\')\\Windows"
base="Waybill-win64-${tag}"; tmp=$(mktemp -d -p "${TMPDIR:-$HOME/.cache}")
sed -e "s/{{DATE}}/$when/" -e "s/{{COMMIT}}/$short/" "$here/README.txt" > "$tmp/README.txt"
scp -q "$tmp/README.txt" "buildpc:C:/ttd/release_readme.txt"
out=$(tools/buildpc/brun.sh "
try {
\$root = 'C:\\ttd\\release'; \$stage = \"\$root\\Waybill\"
if (Test-Path \$root) { Remove-Item \$root -Recurse -Force }
New-Item -ItemType Directory -Force \$stage | Out-Null
robocopy ${gamewin} \$stage /E /XF *.pdb /XD Saved /NFL /NDL /NJH /NJS /NP /MT:8 | Out-Null
if (-not (Test-Path \"\$stage\\Waybill.exe\")) { throw 'no packaged build in ${gamewin}: run tools/buildpc/ue-package.sh' }
Move-Item C:\\ttd\\release_readme.txt \"\$stage\\README.txt\" -Force
# first fit, largest first, at most 1.9 GB of files a zip (packaged content is compressed already: a zip is about its files)
\$cap = 1900000000
\$bins = New-Object System.Collections.ArrayList
foreach (\$f in (Get-ChildItem \$stage -Recurse -File | Sort-Object Length -Descending)) {
  if (\$f.Length -gt \$cap) { throw ('a file is bigger than one zip may be: ' + \$f.FullName + ' (' + \$f.Length + ' bytes)') }
  \$rel = \$f.FullName.Substring(\$root.Length + 1)
  \$b = \$null; foreach (\$x in \$bins) { if (\$x.Size + \$f.Length -le \$cap) { \$b = \$x; break } }
  if (-not \$b) { \$b = [pscustomobject]@{ Size = [int64]0; Files = New-Object System.Collections.ArrayList }; [void]\$bins.Add(\$b) }
  \$b.Size += \$f.Length; [void]\$b.Files.Add(\$rel)
}
# README.txt in the first zip only (a second copy would make Windows ask to replace it)
\$readme = 'Waybill\\README.txt'
foreach (\$x in \$bins) { if (\$x.Files.Contains(\$readme)) { \$x.Files.Remove(\$readme); \$x.Size -= (Get-Item \"\$root\\\$readme\").Length } }
[void]\$bins[0].Files.Add(\$readme)
Set-Location \$root
\$n = \$bins.Count
for (\$i = 0; \$i -lt \$n; \$i++) {
  \$name = if (\$n -eq 1) { '$base.zip' } else { '$base-part' + (\$i + 1) + 'of' + \$n + '.zip' }
  [IO.File]::WriteAllLines(\"\$root\\list\$i.txt\", [string[]]\$bins[\$i].Files)
  & tar.exe -a -c -f \$name -T \"list\$i.txt\"
  if (\$LASTEXITCODE -ne 0) { throw ('zip failed: ' + \$name) }
  'ZIP|' + \$name + '|' + (Get-Item \$name).Length + '|' + \$bins[\$i].Files.Count
}
} catch { 'ERROR: ' + \$_.Exception.Message; exit 1 }
") || { echo "$out" | grep -v -i 'post-quantum\|store now\|server may need' | tail -8; echo "STOPPED on the build PC: nothing published"; exit 1; }
echo "$out" | grep -v '^ZIP|' || true
zips=(); sizes=(); sums=(); total=0
while IFS='|' read -r _ name bytes count; do
  [[ -z "$name" ]] && continue
  (( bytes < 2147483648 )) || { echo "$name is $bytes bytes, over GitHub's 2 GiB per file"; exit 1; }
  echo "$name: $(numfmt --to=iec --suffix=B --format='%.2f' "$bytes") ($bytes bytes, $count files)"
  zips+=("$name"); sizes+=("$(numfmt --to=si --suffix=B --format='%.1f' "$bytes")"); total=$((total + bytes))
done < <(echo "$out" | grep '^ZIP|' | tr -d '\r')
(( ${#zips[@]} )) || { echo "no zip was made"; exit 1; }
if [[ $dry == 1 ]]; then echo "dry run: ${#zips[@]} file(s), $(numfmt --to=iec --suffix=B "$total") in all, left in C:\\ttd\\release on the build PC; nothing published"; rm -rf "$tmp"; exit 0; fi
for z in "${zips[@]}"; do scp -q "buildpc:C:/ttd/release/$z" "$tmp/$z"; sums+=("$(sha256sum "$tmp/$z" | cut -c1-64)"); done
# notes.md: {{ZIP}} becomes the file name(s), {{SIZE}} their size(s), {{SHA256}} their checksum(s)
if (( ${#zips[@]} == 1 )); then zipt="${zips[0]}"; sizet="${sizes[0]}"; sumt="${sums[0]}"
else
  zipt=$(printf '%s` and `' "${zips[@]}"); zipt="${zipt%\` and \`}"
  sizet=$(printf '%s, ' "${sizes[@]}"); sizet="${sizet%, }; unzip all of them into the same folder"
  sumt=""; for i in "${!zips[@]}"; do sumt+="${zips[$i]} ${sums[$i]}; "; done; sumt="${sumt%; }"
fi
python3 - "$here/notes.md" "$tmp/notes.md" "$when" "$short" "$zipt" "$sizet" "$sumt" <<'PY'
import sys
src, dst, when, short, zipt, sizet, sumt = sys.argv[1:]
t = open(src, encoding="utf-8").read()
for k, v in (("{{DATE}}", when), ("{{COMMIT}}", short), ("{{ZIP}}", zipt), ("{{SIZE}}", sizet), ("{{SHA256}}", sumt)):
    t = t.replace(k, v)
open(dst, "w", encoding="utf-8").write(t)
PY
files=(); for z in "${zips[@]}"; do files+=("$tmp/$z"); done
gh release create "$tag" "${files[@]}" --target "$sha" --prerelease --title "$title" --notes-file "$tmp/notes.md"
rm -rf "$tmp"
