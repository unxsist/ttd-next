using System.IO;
using UnrealBuildTool;

// The deterministic simulation (../../../core), compiled into the game as its own module, plus
// the thin engine-side shell around it: the simulation thread and the snapshot hand-over.
// The core's sources live outside game/ and are pulled in through the unity file(s) in Private/.
// The core is plain C++20 without exceptions or RTTI and includes no engine headers; only the
// shell files (WbSim*.cpp) include Unreal's Core.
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

		// Only "Core": the shell needs threads, containers and files; the simulation itself never
		// sees an engine type.
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });
	}
}
