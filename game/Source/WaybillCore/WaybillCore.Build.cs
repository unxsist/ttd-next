using System.IO;
using UnrealBuildTool;

// The deterministic core (../../../core, namespace wb), compiled into the game as its own module, plus the game's one
// door to it (Private/WbCore.cpp, the wbg::Core facade). Every core/src/*.cpp gets a one-line wrapper in
// Private/Core/ (git-ignored), written by Tools/Pc/build.ps1 before each build, so a new core file is picked up
// without touching this module, and each is its own translation unit (bUseUnity = false: the core's files may share
// helper names). The core is plain C++20 without exceptions or RTTI and includes no engine headers.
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
		PublicDependencyModuleNames.AddRange(new string[] { "Core" });

	}
}
