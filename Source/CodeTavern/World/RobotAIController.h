#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "RobotAIController.generated.h"

UCLASS()
class CODETAVERN_API ARobotAIController : public AAIController
{
    GENERATED_BODY()
protected:
    virtual void OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result) override;
};
