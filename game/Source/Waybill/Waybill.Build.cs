using UnrealBuildTool;

// The game: draws the core's state (WaybillCore) and sends it commands. Every file is compiled on its own (helpers in
// anonymous namespaces may share names).
public class Waybill : ModuleRules
{
	public Waybill(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		bUseUnity = false;
		CppStandard = CppStandardVersion.Cpp20;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Json", "RHI", "RenderCore", "Renderer",
			"MeshDescription", "StaticMeshDescription", "Slate", "SlateCore", "ProceduralMeshComponent", "WaybillCore"
		});
		// The interface rasterises its own glyphs at quarter-pixel offsets (Ui/WbUiGlyphs.cpp).
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeType2", "UElibPNG", "zlib");
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore", "ImageWrapper", "AssetRegistry", "Niagara" });
	}
}
