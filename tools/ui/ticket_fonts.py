#!/usr/bin/env python3
"""Makes the interface's ticket-office type (n5-ticket, 2026-11-23) from Archivo (SIL OFL 1.1).

    python3 tools/ui/ticket_fonts.py <Archivo[wdth,wght].ttf> <out dir>

Needs fontTools (pip install fonttools). Archivo is a variable font with a width and a weight axis; the game's
glyph renderer (FreeType, WbUiGlyphs.cpp) and Slate read a font's default instance only, and Slate cannot switch on
OpenType features. So this cuts static instances and makes the tabular figures ('tnum') the default digits, so
numbers stand in fixed columns as if stamped. The source is
https://github.com/google/fonts/raw/main/ofl/archivo/Archivo%5Bwdth,wght%5D.ttf ; the licence is OFL-Archivo.txt
beside the fonts. Archivo declares no Reserved Font Name; the instances are renamed "Archivo Ticket" all the same.
"""
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib import instancer

SRC, OUT = sys.argv[1], sys.argv[2]
CUTS = [  # file, width, weight, style name: one for each of the interface's six faces (EWbFace)
    ("ArchivoTicket-Regular.ttf", 87.5, 400, "SemiCondensed"),
    ("ArchivoTicket-Medium.ttf", 87.5, 500, "SemiCondensed Medium"),
    ("ArchivoTicket-SemiBold.ttf", 87.5, 600, "SemiCondensed SemiBold"),
    ("ArchivoTicket-Bold.ttf", 87.5, 700, "SemiCondensed Bold"),
    ("ArchivoTicket-CondMedium.ttf", 75.0, 520, "Condensed Medium"),
    ("ArchivoTicket-CondSemiBold.ttf", 75.0, 620, "Condensed SemiBold"),
]


def tnum_map(font):
    gsub = font["GSUB"].table
    out = {}
    for fr in gsub.FeatureList.FeatureRecord:
        if fr.FeatureTag != "tnum":
            continue
        for li in fr.Feature.LookupListIndex:
            lk = gsub.LookupList.Lookup[li]
            for st in lk.SubTable:
                if lk.LookupType == 7:
                    st = st.ExtSubTable
                if hasattr(st, "mapping"):
                    out.update(st.mapping)
    return out


for fname, wdth, wght, style in CUTS:
    f = TTFont(SRC)
    f = instancer.instantiateVariableFont(f, {"wdth": wdth, "wght": wght})
    m = tnum_map(f)
    for table in f["cmap"].tables:
        if not table.isUnicode():
            continue
        for cp in list(table.cmap):
            g = table.cmap[cp]
            if g in m and (0x30 <= cp <= 0x39):
                table.cmap[cp] = m[g]
    fam = "Archivo Ticket"
    name = f["name"]
    for rec in list(name.names):
        if rec.nameID in (1, 16):
            name.setName(fam, rec.nameID, rec.platformID, rec.platEncID, rec.langID)
        elif rec.nameID in (2, 17):
            name.setName(style, rec.nameID, rec.platformID, rec.platEncID, rec.langID)
        elif rec.nameID == 4:
            name.setName(f"{fam} {style}", 4, rec.platformID, rec.platEncID, rec.langID)
        elif rec.nameID == 6:
            name.setName((fam + "-" + style).replace(" ", ""), 6, rec.platformID, rec.platEncID, rec.langID)
    f.save(f"{OUT}/{fname}")
    print(fname, "digits tabular:", len({f['hmtx'][f.getBestCmap()[ord(c)]][0] for c in '0123456789'}) == 1)
