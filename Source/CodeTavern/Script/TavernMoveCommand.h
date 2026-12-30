#pragma once

#include "CoreMinimal.h"
#include "TavernWorldCommand.h"
#include "../World/RobotControl.h"
#include "TavernMoveCommand.generated.h"

/** Internal dynamic-delegate bridge. Does not implement movement or change IRobotControl. */
UCLASS(Transient, NotBlueprintable)
class UTavernMoveCommandBridge : public UObject
{
    GENERATED_BODY()
public:
    FTavernCommandResult Begin(const FTavernCommandContext& Context, TConstArrayView<double> Arguments,
        FTavernCommandCompletion Completion);
    void Cancel();
private:
    UFUNCTION()
    void HandleMoveFinished(ERobotMoveOutcome Outcome);
    void Detach();
    TWeakObjectPtr<UObject> Target;
    FTavernCommandCompletion Completion;
    bool bPending = false;
};

CODETAVERN_API TSharedRef<ITavernWorldCommand> MakeTavernMoveCommand();
