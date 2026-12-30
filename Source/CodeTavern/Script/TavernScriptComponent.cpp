#include "TavernScriptComponent.h"
#include "GameFramework/Actor.h"

UTavernScriptComponent::UTavernScriptComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

bool UTavernScriptComponent::StartScript(const FString& Source, UObject* RobotTarget)
{
    check(IsInGameThread());
    if (Result.State == ETavernScriptState::Running) return false;
    ResetScript();
    ActiveInstructionLimit = FMath::Clamp(MaxInstructionsPerRun, 1, 1000000);
    FTavernParseError ParseError;
    if (!FTavernScriptParser::Parse(Source, Program, ParseError))
    {
        Result.Line = ParseError.Line;
        Fail(ParseError.Message);
        return false;
    }
    if (Program.IsEmpty()) { Complete(); return true; }
    Result.Line = Program[0].Line;
    UObject* Object = RobotTarget ? RobotTarget : GetOwner();
    IRobotControl* Robot = IsValid(Object) ? Cast<IRobotControl>(Object) : nullptr;
    if (!Robot) { Fail(TEXT("Target does not implement IRobotControl.")); return false; }
    if (!IsRegistered() || !GetWorld()) { Fail(TEXT("Script component must be registered in a world.")); return false; }
    Target = Object;
    Robot->GetMoveFinishedDelegate().AddUniqueDynamic(this, &UTavernScriptComponent::HandleMoveFinished);
    Result.State = ETavernScriptState::Running;
    SetComponentTickEnabled(true);
    return true;
}

void UTavernScriptComponent::DetachTarget()
{
    if (IRobotControl* Robot = Cast<IRobotControl>(Target.Get()))
        Robot->GetMoveFinishedDelegate().RemoveDynamic(this, &UTavernScriptComponent::HandleMoveFinished);
    Target.Reset();
}

void UTavernScriptComponent::StopScript()
{
    check(IsInGameThread());
    if (Result.State != ETavernScriptState::Running) return;
    Result.State = ETavernScriptState::Stopped;
    const bool bOwnedMove = bWaitingForMove;
    bWaitingForMove = false;
    UObject* Object = Target.Get();
    DetachTarget();
    SetComponentTickEnabled(false);
    if (bOwnedMove)
        if (IRobotControl* Robot = Cast<IRobotControl>(Object)) Robot->StopRobot();
}

void UTavernScriptComponent::ResetScript()
{
    check(IsInGameThread());
    StopScript();
    DetachTarget();
    SetComponentTickEnabled(false);
    bWaitingForMove = false;
    Program.Reset();
    Environment.Reset();
    NextInstruction = 0;
    Result = FTavernScriptResult();
}

void UTavernScriptComponent::Fail(const FString& Message)
{
    Result.State = ETavernScriptState::Error;
    Result.Message = Message;
    bWaitingForMove = false;
    SetComponentTickEnabled(false);
    DetachTarget();
}

void UTavernScriptComponent::Complete()
{
    Result.State = ETavernScriptState::Completed;
    Result.Line = 0;
    SetComponentTickEnabled(false);
    DetachTarget();
}

void UTavernScriptComponent::HandleMoveFinished(ERobotMoveOutcome Outcome)
{
    if (Result.State != ETavernScriptState::Running || !bWaitingForMove) return;
    bWaitingForMove = false;
    if (Outcome != ERobotMoveOutcome::Reached)
    {
        Fail(Outcome == ERobotMoveOutcome::Stopped ? TEXT("Movement was stopped externally.") : TEXT("Movement failed."));
        return;
    }
    ++NextInstruction;
    ++Result.CompletedCommands;
    if (NextInstruction == Program.Num()) Complete();
}

void UTavernScriptComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (Result.State != ETavernScriptState::Running) return;
    IRobotControl* Robot = Cast<IRobotControl>(Target.Get());
    if (!Robot) { Fail(TEXT("Robot target was destroyed.")); return; }
    if (bWaitingForMove) return;
    const int32 Budget = FMath::Clamp(MaxOperationsPerTick, 1, 256);
    for (int32 Operations = 0; Operations < Budget && NextInstruction < Program.Num(); ++Operations)
    {
        const FTavernInstruction& Instruction = Program[NextInstruction];
        Result.Line = Instruction.Line;
        if (Result.ExecutedInstructions >= ActiveInstructionLimit)
        {
            Fail(FString::Printf(TEXT("Total instruction limit exceeded (%d). Possible infinite loop."), ActiveInstructionLimit));
            return;
        }
        ++Result.ExecutedInstructions;
        switch (Instruction.Opcode)
        {
        case ETavernOpcode::JumpIfFalse:
        case ETavernOpcode::Jump:
        {
            if (Instruction.JumpTarget < 0 || Instruction.JumpTarget > Program.Num())
            {
                Fail(TEXT("Invalid control flow target."));
                return;
            }
            double Condition = 0;
            FString Error;
            if (Instruction.Opcode == ETavernOpcode::JumpIfFalse && !Environment.Evaluate(Instruction.X, Condition, Error))
            {
                Fail(Error);
                return;
            }
            NextInstruction = Instruction.Opcode == ETavernOpcode::Jump || Condition == 0
                ? Instruction.JumpTarget : NextInstruction + 1;
            // Control flow consumes the tick budget, but is not a completed user command.
            break;
        }
        case ETavernOpcode::Assign:
        {
            double Value = 0;
            FString Error;
            if (!Environment.Evaluate(Instruction.X, Value, Error) || !Environment.Assign(Instruction.Variable, Value, Error))
            {
                Fail(Error);
                return;
            }
            ++NextInstruction;
            ++Result.CompletedCommands;
            break;
        }
        case ETavernOpcode::Move:
        {
            double X = 0, Y = 0;
            FString Error;
            if (!Environment.Evaluate(Instruction.X, X, Error) || !Environment.Evaluate(Instruction.Y, Y, Error))
            {
                Fail(Error);
                return;
            }
            const ERobotMoveResult MoveResult = Robot->MoveToPoint(FVector(X, Y, FloorZ));
            if (MoveResult == ERobotMoveResult::Started)
            {
                bWaitingForMove = true;
                return;
            }
            if (MoveResult != ERobotMoveResult::AlreadyAtGoal)
            {
                Fail(FString::Printf(TEXT("move rejected: %s"), *UEnum::GetValueAsString(MoveResult)));
                return;
            }
            ++NextInstruction;
            ++Result.CompletedCommands;
            break;
        }
        default:
            Fail(TEXT("Unsupported instruction."));
            return;
        }
    }
    if (NextInstruction == Program.Num()) Complete();
}

void UTavernScriptComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopScript();
    DetachTarget();
    Super::EndPlay(EndPlayReason);
}
