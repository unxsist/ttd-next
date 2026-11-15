#include "Modules/ModuleManager.h"
#include "WbLoading.h"

// [interface] The game's module puts the loading screen up for the first level the engine loads (the main menu's world
// or the game named on the command line), so the start is never black: the movie player draws it on its own thread.
class FWaybillModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		FWbLoading::Begin(TEXT("Waybill"), TEXT("STARTING"), FWbLoading::EraPicture(1905));
		FWbLoading::SetupScreen();
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FWaybillModule, Waybill, "Waybill");
