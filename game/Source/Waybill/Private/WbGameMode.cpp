#include "WbGameMode.h"
#include "GameFramework/PlayerController.h"

AWbGameMode::AWbGameMode()
{
	DefaultPawnClass = nullptr;
	PlayerControllerClass = APlayerController::StaticClass();
	HUDClass = nullptr;
}
