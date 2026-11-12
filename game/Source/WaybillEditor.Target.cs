using UnrealBuildTool;

public class WaybillEditorTarget : TargetRules
{
	public WaybillEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Waybill", "WaybillCore" });
	}
}
