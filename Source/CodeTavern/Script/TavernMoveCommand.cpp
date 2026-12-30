#include "TavernMoveCommand.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
class FMoveCommand final : public ITavernWorldCommand
{
public:
    FMoveCommand() : Bridge(NewObject<UTavernMoveCommandBridge>()) {}
    virtual ~FMoveCommand() override { Bridge->Cancel(); }
    virtual FTavernCommandResult Begin(const FTavernCommandContext& Context, TConstArrayView<double> Arguments,
        FTavernCommandCompletion Completion) override
    { return Bridge->Begin(Context, Arguments, MoveTemp(Completion)); }
    virtual void Cancel() override { Bridge->Cancel(); }
private:
    TStrongObjectPtr<UTavernMoveCommandBridge> Bridge;
};
}

TSharedRef<ITavernWorldCommand> MakeTavernMoveCommand() { return MakeShared<FMoveCommand>(); }

void UTavernMoveCommandBridge::Detach()
{
    if (IRobotControl* Robot = Cast<IRobotControl>(Target.Get()))
        Robot->GetMoveFinishedDelegate().RemoveDynamic(this, &UTavernMoveCommandBridge::HandleMoveFinished);
    Target.Reset();
    bPending = false;
}

FTavernCommandResult UTavernMoveCommandBridge::Begin(const FTavernCommandContext& Context,
    TConstArrayView<double> Arguments, FTavernCommandCompletion InCompletion)
{
    check(IsInGameThread());
    if (bPending) return FTavernCommandResult::Failure(ETavernCommandError::Busy, TEXT("move command is already pending."));
    if (Arguments.Num() != 2 || !FMath::IsFinite(Arguments[0]) || !FMath::IsFinite(Arguments[1]) || !FMath::IsFinite(Context.FloorZ))
        return FTavernCommandResult::Failure(ETavernCommandError::InvalidArguments, TEXT("move rejected: InvalidTarget"));
    IRobotControl* Robot = Cast<IRobotControl>(Context.Target.Get());
    if (!Robot) return FTavernCommandResult::Failure(ETavernCommandError::Unavailable, TEXT("Robot target is unavailable."));
    Target = Context.Target;
    Completion = MoveTemp(InCompletion);
    Robot->GetMoveFinishedDelegate().AddUniqueDynamic(this, &UTavernMoveCommandBridge::HandleMoveFinished);
    bPending = true;
    const ERobotMoveResult Result = Robot->MoveToPoint(FVector(Arguments[0], Arguments[1], Context.FloorZ));
    if (Result == ERobotMoveResult::Started) return FTavernCommandResult::Pending();
    Detach();
    Completion = nullptr;
    if (Result == ERobotMoveResult::AlreadyAtGoal) return FTavernCommandResult::Success();
    const ETavernCommandError Code = Result == ERobotMoveResult::Busy ? ETavernCommandError::Busy
        : Result == ERobotMoveResult::InvalidTarget ? ETavernCommandError::InvalidArguments
        : Result == ERobotMoveResult::NoController || Result == ERobotMoveResult::NoNavigation ? ETavernCommandError::Unavailable
        : ETavernCommandError::Rejected;
    return FTavernCommandResult::Failure(Code, FString::Printf(TEXT("move rejected: %s"), *UEnum::GetValueAsString(Result)));
}

void UTavernMoveCommandBridge::HandleMoveFinished(ERobotMoveOutcome Outcome)
{
    if (!bPending) return;
    FTavernCommandCompletion Callback = MoveTemp(Completion);
    Detach();
    if (Callback)
        Callback(Outcome == ERobotMoveOutcome::Reached ? FTavernCommandResult::Success()
            : FTavernCommandResult::Failure(Outcome == ERobotMoveOutcome::Stopped ? ETavernCommandError::Cancelled : ETavernCommandError::Failed,
                Outcome == ERobotMoveOutcome::Stopped ? TEXT("Movement was stopped externally.") : TEXT("Movement failed.")));
}

void UTavernMoveCommandBridge::Cancel()
{
    check(IsInGameThread());
    const bool bOwnedMove = bPending;
    UObject* Object = Target.Get();
    Completion = nullptr;
    Detach();
    if (bOwnedMove)
        if (IRobotControl* Robot = Cast<IRobotControl>(Object)) Robot->StopRobot();
}
