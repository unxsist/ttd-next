using UnrealBuildTool;

public class Waybill : ModuleRules
{
	public Waybill(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "Json", "RHI", "RenderCore", "Renderer",
			"MeshDescription", "StaticMeshDescription", "Slate", "SlateCore", "WaybillCore"
		});
		if (Target.bBuildEditor)
		{
			// Editor-only helpers called from the headless Python scripts (the Landscape spike).
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "Landscape" });
		}
	}
}
