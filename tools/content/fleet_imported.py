#!/usr/bin/env python3
"""Lists the roster's bodies (assets and trailers of content/vehicles.wbveh) that are not in an Unreal checkout's
import_state.json, i.e. that the build made from that checkout would not have. Run from the repository root:
    tools/buildpc/brun.sh '(Get-Content C:\\dev\\ttd-next\\game\\Content\\Data\\import_state.json -Raw | ConvertFrom-Json).PSObject.Properties.Name -join " "' > imported.txt
    python3 tools/content/fleet_imported.py imported.txt
Exits 1 when any is missing: hold them (tools/content/fleet_hold.txt) or have them imported before the build."""
import re, sys

imp = set(open(sys.argv[1]).read().split())
s = open('content/vehicles.wbveh').read()
missing = {}
for m in re.finditer(r'^vehicle (\S+)\n(.*?)^end$', s, re.M | re.S):
    vid, b = m.group(1), m.group(2)
    a = re.search(r'^  asset (\S+)$', b, re.M)
    t = re.search(r'^  trailer (\S+)', b, re.M)
    for x in [a.group(1) if a else vid] + ([t.group(1)] if t else []):
        if x not in imp:
            missing.setdefault(x, []).append(vid)
for k, v in sorted(missing.items()):
    print(f'not imported: {k} ({len(v)} rows: {" ".join(v[:3])}{" ..." if len(v) > 3 else ""})')
print(f'{len(missing)} bodies not imported')
sys.exit(1 if missing else 0)
