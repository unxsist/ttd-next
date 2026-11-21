"""Builds /Game/Tiles/Fx/NS_Steam: the engine's lightweight fountain template turned into chimney steam by the game
module's wb.steamfx command (game/Source/Waybill/Private/WbSteamFx.cpp), which sets each module's properties by
reflection. Run after tiles_assets.py (the sprite material).   tools/buildpc/tiles-ue.sh art/unreal/steam_fx.py [dump]"""
import sys
import unreal

EDITS = [
    "NiagaraStatelessEmitter|SpawnInfos|((Type=Rate,Rate=(Min=14.000000,Max=14.000000,ChannelConstantsAndRanges=(14.000000))))",
    "NiagaraStatelessEmitter|FixedBounds|(Min=(X=-2000.000000,Y=-2000.000000,Z=-300.000000),Max=(X=2000.000000,Y=2000.000000,Z=2000.000000),IsValid=True)",
    "NiagaraStatelessEmitter|EmitterState|(MaxDistance=10000000.000000,VisibilityCullDelay=5.000000)",
    "NiagaraStatelessModule_GravityForce|bModuleEnabled|False",
    "NiagaraStatelessModule_AddVelocity|ConeVelocityDistribution|(Min=170.000000,Max=260.000000,Mode=UniformRange,ChannelConstantsAndRanges=(170.000000,260.000000))",
    "NiagaraStatelessModule_AddVelocity|ConeAngle|14.0",
    "NiagaraStatelessModule_Drag|bModuleEnabled|True",
    "NiagaraStatelessModule_Drag|DragDistribution|(Min=0.900000,Max=0.900000,Mode=UniformConstant,ChannelConstantsAndRanges=(0.900000))",
    "NiagaraStatelessModule_CurlNoiseForce|bModuleEnabled|True",
    "NiagaraStatelessModule_CurlNoiseForce|NoiseStrength|60.0",
    "NiagaraStatelessModule_CurlNoiseForce|NoiseFrequency|300.0",
    "NiagaraStatelessModule_InitializeParticle|LifetimeDistribution|(Min=2.200000,Max=3.000000,Mode=UniformRange,ChannelConstantsAndRanges=(2.200000,3.000000))",
    "NiagaraStatelessModule_InitializeParticle|SpriteSizeDistribution|(Min=(X=70.000000,Y=70.000000),Max=(X=100.000000,Y=100.000000),Mode=UniformRange,ChannelConstantsAndRanges=(70.000000,100.000000))",
    "NiagaraStatelessModule_ShapeLocation|SphereRadius|(Max=15.000000,Mode=UniformRange,ChannelConstantsAndRanges=(0.000000,15.000000))",
    "NiagaraStatelessModule_ScaleSpriteSize|bModuleEnabled|True",
    "NiagaraStatelessModule_ScaleSpriteSize|ScaleDistribution|(Values=((X=0.600000,Y=0.600000),(X=4.000000,Y=4.000000)),ValuesTimeRange=(X=0.000000,Y=1.000000),Mode=NonUniformCurve)",
    "NiagaraStatelessModule_ScaleColor|bModuleEnabled|True",
    "NiagaraSpriteRendererProperties|Material|/Script/Engine.Material'/Game/Tiles/Materials/M_TileSteamSprite.M_TileSteamSprite'",
]
args = sys.argv[1:]
cmd = "wb.steamfx dump" if args and args[0] == "dump" else "wb.steamfx make " + " ".join(EDITS)
unreal.SystemLibrary.execute_console_command(None, cmd)
unreal.log("=== steam_fx done")
