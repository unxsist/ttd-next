#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "WbGameMode.generated.h"

/** Builds the world in code on the empty Entry map: there are no level assets. */
UCLASS()
class WAYBILL_API AWbGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AWbGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void StartPlay() override;

private:
	void ApplyRendererSettings();
};
