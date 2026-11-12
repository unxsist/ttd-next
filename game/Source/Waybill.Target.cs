using UnrealBuildTool;

public class WaybillTarget : TargetRules
{
	public WaybillTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Waybill", "WaybillCore" });
	}
}
