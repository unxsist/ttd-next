// The county generator, compiled into the game for the new game screen: a new county from a seed.
// tools/mapgen/county.cpp is a command-line program; here it is included whole with its main() renamed
// and run with the arguments the command line would give it. Nothing of it is copied or changed: the
// county a seed makes in the game is the county the tool makes. Plain C++: no engine header.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "wb/balance.h"
#include "wb/mapfile.h"
#include "wb/text.h"
#include "wb/world.h"

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4100 4189 4244 4267 4456 4457 4458 4459 4701 4702 4996)
#endif
#define main WbCountyMain
#include "../../../../tools/mapgen/county.cpp"
#undef main
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

#include "WbUiSimHost.h"

bool FWbUiSimHost::MakeCounty(unsigned long long Seed, const std::string& ContentDir, const std::string& OutFile, std::string& Err, int Size, int Year, bool bCoast)
{
	// The generator keeps its seed in a global of its own: one county at a time.
	static std::mutex Lock;
	std::lock_guard<std::mutex> Hold(Lock);
	std::string SeedText = std::to_string(Seed), Out = OutFile, Content = ContentDir;
	std::vector<std::string> Args = { "county", "--seed", SeedText, "--out", Out, "--content", Content, "--quiet" };
	// The decades: the 4 km county (--size 512), and a county as it stands in a later year (--year: its towns grown).
	if (Size > 0) { Args.push_back("--size"); Args.push_back(std::to_string(Size)); }
	if (Year > 0) { Args.push_back("--year"); Args.push_back(std::to_string(Year)); }
	// Night 3: a coastal county (Sallowwold: the sea to the east). Always said, either way: the generator keeps it in a
	// global, and an inland county after a coastal one must not inherit the sea.
	Args.push_back("--coast"); Args.push_back(bCoast ? "east" : "none");
	std::vector<char*> Argv;
	for (std::string& A : Args) { Argv.push_back(A.data()); }
	Argv.push_back(nullptr);
	if (WbCountyMain(static_cast<int>(Argv.size()) - 1, Argv.data()) != 0)
	{
		Err = "seed " + SeedText + " makes no county";
		return false;
	}
	return true;
}
