using UnrealBuildTool;

public class Waybill : ModuleRules
{
	public Waybill(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// [interface] Every file compiles on its own, as it has until now: UnrealBuildTool switches a game module to
		// unity builds at 32 source files, the interface's files crossed that line, and several files here define
		// the same helpers in anonymous namespaces (V3 in WbRailWorld.cpp and WbTrainRender.cpp, Up, Rails).
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Json", "RHI", "RenderCore", "Renderer",
			"MeshDescription", "StaticMeshDescription", "Slate", "SlateCore", "WaybillCore"
		});
		// [interface] The interface rasterises its own glyphs at quarter-pixel offsets (Ui/WbUiGlyphs.cpp).
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeType2", "UElibPNG", "zlib");   // FreeType needs the other two
		// >>> rail (second engineer): the steam's sorted quads are one procedural mesh (WbSteam.cpp)
		PublicDependencyModuleNames.Add("ProceduralMeshComponent");
		// <<< rail
		if (Target.bBuildEditor)
		{
			// Editor-only helpers called from the headless Python scripts (the Landscape spike).
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Landscape" });
		}
	}
}
