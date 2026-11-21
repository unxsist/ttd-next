#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WbGameMode.generated.h"

/** The world is built in code on the engine's empty Entry map (UWbGame); no pawn, the camera rig is the view. */
UCLASS()
class WAYBILL_API AWbGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWbGameMode();
};
