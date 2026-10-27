#include "TavernGameMode.h"
#include "TavernRobot.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"

ATavernGameMode::ATavernGameMode()
{
    // The robot belongs to its AI controller; the player only observes the world.
    DefaultPawnClass = nullptr;
}

void ATavernGameMode::StartPlay()
{
    Super::StartPlay();
    for (TActorIterator<ATavernRobot> It(GetWorld()); It; ++It)
    {
        if (APlayerController* Player = GetWorld()->GetFirstPlayerController())
        {
            Player->bAutoManageActiveCameraTarget = false;
            Player->SetViewTarget(*It);
        }
        return;
    }
    UE_LOG(LogTemp, Warning, TEXT("Code Tavern: place a TavernRobot in the level."));
}
