#include "RobotAIController.h"
#include "TavernRobot.h"
#include "Navigation/PathFollowingComponent.h"

void ARobotAIController::OnMoveCompleted(FAIRequestID RequestID, const FPathFollowingResult& Result)
{
    Super::OnMoveCompleted(RequestID, Result);
    if (ATavernRobot* Robot = Cast<ATavernRobot>(GetPawn()))
    {
        const ERobotMoveOutcome Outcome = Result.IsSuccess() ? ERobotMoveOutcome::Reached
            : (Result.Code == EPathFollowingResult::Aborted ? ERobotMoveOutcome::Stopped : ERobotMoveOutcome::Failed);
        Robot->FinishMove(RequestID, Outcome);
    }
}
