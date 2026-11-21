"""Runs the game module's wb.steamfx console command in the editor (dump, or make with Class|Property|Value edits)."""
import sys
import unreal
args = " ".join(sys.argv[1:]) or "dump"
unreal.SystemLibrary.execute_console_command(None, f"wb.steamfx {args}")
unreal.log("=== steam_fx done")
