#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "TavernGameMode.generated.h"

UCLASS()
class CODETAVERN_API ATavernGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    ATavernGameMode();
    virtual void StartPlay() override;
};
