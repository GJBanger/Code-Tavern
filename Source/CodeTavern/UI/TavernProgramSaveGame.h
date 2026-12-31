#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "TavernProgramSaveGame.generated.h"

USTRUCT()
struct FTavernSavedProgram
{
    GENERATED_BODY()
    UPROPERTY(SaveGame)
    FString Name;
    UPROPERTY(SaveGame)
    FString Source;
};

/** Editor source library only. Never contains actors, resources, execution state or world saves. */
UCLASS()
class CODETAVERN_API UTavernProgramSaveGame : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame)
    FString FormatId;
    UPROPERTY(SaveGame)
    int32 FormatVersion = 0;
    UPROPERTY(SaveGame)
    int32 Revision = 0;
    UPROPERTY(SaveGame)
    TArray<FTavernSavedProgram> Programs;
    UPROPERTY(SaveGame)
    uint32 Integrity = 0;
};
