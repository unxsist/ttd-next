using System.IO;
using UnrealBuildTool;

// The deterministic simulation (../../../core), compiled into the game as its own module.
// The sources live outside game/: they are pulled in through the unity file(s) in Private/.
// The core is plain C++20 without exceptions or RTTI and includes no engine headers.
public class WaybillCore : ModuleRules
{
	public WaybillCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.NoPCHs;
		bUseUnity = false;
		CppStandard = CppStandardVersion.Cpp20;
		bEnableExceptions = false;
		bUseRTTI = false;

		string CoreRoot = Path.GetFullPath(Path.Combine(ModuleDirectory, "..", "..", "..", "core"));
		PublicIncludePaths.Add(Path.Combine(CoreRoot, "include"));
		PrivateIncludePaths.Add(CoreRoot);
		PrivateIncludePaths.Add(Path.Combine(CoreRoot, "src"));
		PublicDefinitions.Add("WB_CORE_IN_UNREAL=1");

		// Only "Core" for the module boilerplate; the simulation itself never sees an engine type.
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
