using UnrealBuildTool;

public class Waybill : ModuleRules
{
	public Waybill(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		// Every source file is its own translation unit. In a unity build which files share one depends on
		// their sizes, and the files of this module reuse names in their anonymous namespaces (ReadVec, V3, Up):
		// adding a file moved the boundaries and the build broke with redefinitions that nobody had written.
		bUseUnity = false;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Json", "RHI", "RenderCore", "Renderer",
			"MeshDescription", "StaticMeshDescription", "Slate", "SlateCore", "WaybillCore"
		});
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
