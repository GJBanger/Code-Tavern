#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "AITypes.h"
#include "RobotControl.h"
#include "TavernRobot.generated.h"

class UStaticMeshComponent;
class UCameraComponent;

UCLASS()
class CODETAVERN_API ATavernRobot : public ACharacter, public IRobotControl
{
    GENERATED_BODY()
public:
    ATavernRobot();
    virtual ERobotMoveResult MoveToPoint(const FVector& Target) override;
    virtual void StopRobot() override;
    virtual FRobotMoveFinished& GetMoveFinishedDelegate() override { return OnMoveFinished; }

    UPROPERTY(BlueprintAssignable, Category="Robot|Commands")
    FRobotMoveFinished OnMoveFinished;

    UFUNCTION(BlueprintPure, Category="Robot|Commands")
    bool IsRobotMoving() const { return bMoving; }

    // Internal navigation callback; request IDs prevent completion of stale actions.
    void FinishMove(FAIRequestID RequestID, ERobotMoveOutcome Outcome);

protected:
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Robot|Visual")
    TObjectPtr<UStaticMeshComponent> Body;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Robot|Visual")
    TObjectPtr<UStaticMeshComponent> Eye;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Robot|Camera")
    TObjectPtr<UCameraComponent> Camera;

private:
    bool bMoving = false;
    FAIRequestID ActiveRequest;
};
