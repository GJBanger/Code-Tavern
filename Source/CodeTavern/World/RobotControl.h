#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "RobotControl.generated.h"

UENUM(BlueprintType)
enum class ERobotMoveResult : uint8
{
    Started, AlreadyAtGoal, Busy, InvalidTarget, NoController, NoNavigation, Unreachable
};

UENUM(BlueprintType)
enum class ERobotMoveOutcome : uint8
{
    Reached, Stopped, Failed
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FRobotMoveFinished, ERobotMoveOutcome, Outcome);

UINTERFACE(MinimalAPI, meta=(CannotImplementInterfaceInBlueprint))
class URobotControl : public UInterface
{
    GENERATED_BODY()
};

/** World API: call on the game thread. No parser or script runtime dependency. */
class CODETAVERN_API IRobotControl
{
    GENERATED_BODY()
public:
    /** Completion source for native command consumers. */
    virtual FRobotMoveFinished& GetMoveFinishedDelegate() = 0;

    /** Started completes asynchronously; all other results are immediate, with no completion event.
     * Busy rejects a second command without replacing the active one. Target is a floor position. */
    UFUNCTION(BlueprintCallable, Category="Robot|Commands")
    virtual ERobotMoveResult MoveToPoint(const FVector& Target) = 0;

    /** Idempotent; stops the current navigation request and velocity immediately. */
    UFUNCTION(BlueprintCallable, Category="Robot|Commands")
    virtual void StopRobot() = 0;
};
