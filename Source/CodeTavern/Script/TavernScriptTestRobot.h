#pragma once

#include "CoreMinimal.h"
#include "../World/RobotControl.h"
#include "TavernScriptTestRobot.generated.h"

/** In-memory Automation fixture; never placed in a level and never uses navigation. */
UCLASS(Transient, NotBlueprintable)
class UTavernScriptTestRobot : public UObject, public IRobotControl
{
    GENERATED_BODY()
public:
    virtual FRobotMoveFinished& GetMoveFinishedDelegate() override { return MoveFinished; }
    virtual ERobotMoveResult MoveToPoint(const FVector& Target) override
    {
        Targets.Add(Target);
        if (bPending) return ERobotMoveResult::Busy;
        bPending = MoveResult == ERobotMoveResult::Started;
        return MoveResult;
    }
    virtual void StopRobot() override
    {
        ++StopCalls;
        if (bPending) Finish(ERobotMoveOutcome::Stopped);
    }
    void Finish(ERobotMoveOutcome Outcome)
    {
        if (!bPending) return;
        bPending = false;
        MoveFinished.Broadcast(Outcome);
    }

    ERobotMoveResult MoveResult = ERobotMoveResult::Started;
    TArray<FVector> Targets;
    int32 StopCalls = 0;
    bool bPending = false;
private:
    UPROPERTY()
    FRobotMoveFinished MoveFinished;
};
