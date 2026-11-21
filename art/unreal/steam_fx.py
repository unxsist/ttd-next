"""Builds /Game/Tiles/Fx/NS_Steam: the engine's lightweight fountain template turned into chimney steam by the game
module's wb.steamfx command (game/Source/Waybill/Private/WbSteamFx.cpp), which sets each module's properties by
reflection. Run after tiles_assets.py (the sprite material).   tools/buildpc/tiles-ue.sh art/unreal/steam_fx.py [dump]"""
import sys
import unreal

EDITS = [
    "NiagaraStatelessEmitter|SpawnInfos|((Type=Rate,Rate=(Min=18.000000,Max=18.000000,ChannelConstantsAndRanges=(18.000000))))",
    "NiagaraStatelessEmitter|FixedBounds|(Min=(X=-2000.000000,Y=-2000.000000,Z=-300.000000),Max=(X=2000.000000,Y=2000.000000,Z=2000.000000),IsValid=True)",
    "NiagaraStatelessEmitter|EmitterState|(MaxDistance=10000000.000000,VisibilityCullDelay=5.000000)",
    "NiagaraStatelessModule_GravityForce|bModuleEnabled|False",
    "NiagaraStatelessModule_AddVelocity|ConeVelocityDistribution|(Min=260.000000,Max=380.000000,Mode=UniformRange,ChannelConstantsAndRanges=(260.000000,380.000000))",
    "NiagaraStatelessModule_AddVelocity|ConeAngle|14.0",
    "NiagaraStatelessModule_Drag|bModuleEnabled|True",
    "NiagaraStatelessModule_Drag|DragDistribution|(Min=0.450000,Max=0.450000,Mode=UniformConstant,ChannelConstantsAndRanges=(0.450000))",
    "NiagaraStatelessModule_CurlNoiseForce|bModuleEnabled|True",
    "NiagaraStatelessModule_CurlNoiseForce|NoiseStrength|60.0",
    "NiagaraStatelessModule_CurlNoiseForce|NoiseFrequency|300.0",
    "NiagaraStatelessModule_InitializeParticle|LifetimeDistribution|(Min=3.000000,Max=4.000000,Mode=UniformRange,ChannelConstantsAndRanges=(3.000000,4.000000))",
    "NiagaraStatelessModule_InitializeParticle|SpriteSizeDistribution|(Min=(X=150.000000,Y=150.000000),Max=(X=220.000000,Y=220.000000),Mode=UniformRange,ChannelConstantsAndRanges=(150.000000,220.000000))",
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
