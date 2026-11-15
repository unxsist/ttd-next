using UnrealBuildTool;

public class Waybill : ModuleRules
{
	public Waybill(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// >>> ground (fourth engineer): every file is compiled on its own. In a unity build the files are
		// glued together in an order that changes whenever a file is added, and the helpers that
		// several files keep in their anonymous namespaces (ReadVec, V3, Up, Mix, BoxBlur) then collide:
		// the merge of the railway and the ground did not compile until this was set.
		bUseUnity = false;
		// <<< ground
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
		// >>> sound: the mixer's output is a synth component (Audio/WbAudio.cpp)
		PrivateDependencyModuleNames.Add("AudioMixer");
		// <<< sound
		// [interface] The loading screen: the movie player draws it on its own thread; pumping the window's messages; pictures from disk.
		PrivateDependencyModuleNames.AddRange(new string[] { "MoviePlayer", "ApplicationCore", "ImageWrapper" });
		if (Target.bBuildEditor)
		{
			// Editor-only helpers called from the headless Python scripts (the Landscape spike).
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Landscape" });
		}
	}
}
