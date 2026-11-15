using UnrealBuildTool;

public class WaybillTarget : TargetRules
{
	public WaybillTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.AddRange(new string[] { "Waybill", "WaybillCore" });
		// big maps and memory (night 3): a Shipping build keeps the plain name Waybill.exe, so the scripts, the launcher
		// and the desktop shortcut find it whichever configuration was packaged (tools/buildpc/ue-package.sh --shipping).
		if (Target.Configuration == UnrealTargetConfiguration.Shipping)
		{
			UndecoratedConfiguration = UnrealTargetConfiguration.Shipping;
		}
	}
}
