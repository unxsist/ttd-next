#!/usr/bin/env python3
"""Compiles the weathering function's HLSL on the small machine, without Unreal.

    tools/weather/check_shader.py

Takes CODE, PACK and COLOURS out of game/Tools/Editor/wb_weather.py, wraps the code in a function with
the same inputs the material graph gives it, and runs glslangValidator's HLSL front end over it. It
catches typos, undeclared names and type errors in seconds; it does not prove the shader compiles in
Unreal (other compiler, other built-ins), so a material build on the build PC is still the test.
"""
import ast
import os
import subprocess
import sys
import tempfile

REPO = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
src = open(os.path.join(REPO, "game", "Tools", "Editor", "wb_weather.py"), encoding="utf-8").read()
vals = {}
for node in ast.parse(src).body:
    if isinstance(node, ast.Assign) and isinstance(node.targets[0], ast.Name) and node.targets[0].id in ("PACK", "COLOURS", "CODE"):
        vals[node.targets[0].id] = ast.literal_eval(node.value)
PACK, COLOURS, CODE = vals["PACK"], vals["COLOURS"], vals["CODE"]

defines = "\n".join(f"#define k_{f} {name[2:]}.{'xyzw'[i]}" for name, fields in PACK for i, f in enumerate(fields))
undefs = "\n".join(f"#undef k_{f}" for _, fields in PACK for f in fields)
args = ["float3 C", "float R", "float Mt", "float3 NW", "float4 M", "float3 LP", "float3 WP", "float3 WR", "float3 NL", "float3 VN", "float3 XW",
        "float3 YW", "float3 ZW", "float3 Cam", "float Depth", "float2 TanFov", "float2 ViewSize", "float4 Inst", "float4 Asset"]
args += [f"float4 Soot{i}" for i in range(4)] + [f"float4 {n[2:]}" for n, _ in PACK] + [f"float4 {n[2:]}" for n, _ in COLOURS]
args += ["float4 Glob", "float4 Glob2", "float4 Glob3", "float4 North", "float4 GainA", "float4 GainB"]
outs = ["out float ORough", "out float OMetal", "out float3 ONormal", "out float OSky", "out float OWet"]
values = ["p.xyz", "p.x", "p.y", "p.xyz", "p", "p.xyz", "p.xyz", "p.xyz", "p.xyz", "p.xyz", "p.xyz", "p.yzx", "p.zxy", "p.xyz", "p.w", "p.xy", "p.xy", "p", "p"]
values += ["p"] * (4 + len(PACK) + len(COLOURS) + 6) + ["ORough", "OMetal", "ONormal", "OSky", "OWet"]
hlsl = "\n".join(f"Texture2D {t}; SamplerState {t}Sampler;" for t in ("TexMacro", "TexMid", "TexFine", "TexStrip", "TexMoss", "TexRust"))
hlsl += "\nfloat3 Weather(" + ", ".join(args + outs) + ")\n{\n" + defines + "\n" + CODE + "\n" + undefs + "\n}\n"
hlsl += ("float4 main(float4 p : SV_Position) : SV_Target { float ORough, OMetal, OSky, OWet; float3 ONormal; float3 c = Weather("
         + ", ".join(values) + "); return float4(c + ONormal * ORough * OMetal * OSky * OWet, 1); }\n")

with tempfile.TemporaryDirectory() as tmp:
    path = os.path.join(tmp, "wx_check.hlsl")
    open(path, "w").write(hlsl)
    run = subprocess.run(["glslangValidator", "-D", "-S", "frag", "-e", "main", "--auto-map-bindings", "--auto-map-locations", "-V", "-o",
                          os.path.join(tmp, "wx.spv"), path], capture_output=True, text=True)
    out = [line for line in (run.stdout + run.stderr).splitlines() if line.strip() and not line.strip().endswith("wx_check.hlsl")]
    # The function body starts after the texture declarations, the signature, the brace and the defines.
    offset = 6 + 2 + len(defines.splitlines())
    for line in out:
        print(line, f"(wb_weather.py CODE line about {int(line.split(':')[2]) - offset})" if line.startswith("ERROR") and line.split(":")[2].strip().isdigit() else "")
    print("weathering shader: " + ("OK" if run.returncode == 0 else "FAILED"))
    sys.exit(run.returncode)
