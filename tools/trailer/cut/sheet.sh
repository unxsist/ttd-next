#!/bin/bash
# One frame a second of a film in a sheet, small enough to commit (tr-cut).
#   tools/trailer/cut/sheet.sh <film.mp4> <sheet.jpg>
set -eu
ffmpeg -v error -y -i "$1" -vf "fps=1,scale=320:-2,drawtext=fontfile=game/Content/Ui/Fonts/ArchivoTicket-Medium.ttf:text='%{eif\:t\:d}':x=6:y=6:fontsize=20:fontcolor=white:box=1:boxcolor=black@0.5,tile=8x12:padding=4:color=0x222222" -frames:v 1 -q:v 12 "$2"
ls -la "$2"
