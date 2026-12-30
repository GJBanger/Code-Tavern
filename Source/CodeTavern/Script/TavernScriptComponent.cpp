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
    if (!FTavernScriptParser::Parse(Source, Program, Functions, ParseError))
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
    ClearCallStack();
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
    Functions.Reset();
    ClearCallStack();
    Environment.Reset();
    NextInstruction = 0;
    Result = FTavernScriptResult();
}

void UTavernScriptComponent::Fail(const FString& Message)
{
    Result.State = ETavernScriptState::Error;
    ClearCallStack();
    Result.Message = Message;
    bWaitingForMove = false;
    SetComponentTickEnabled(false);
    DetachTarget();
}

void UTavernScriptComponent::Complete()
{
    if (!CallStack.IsEmpty()) { Fail(TEXT("Function execution left its body without an exit.")); return; }
    Result.State = ETavernScriptState::Completed;
    Result.Line = 0;
    SetComponentTickEnabled(false);
    DetachTarget();
}

void UTavernScriptComponent::ClearCallStack()
{
    CallStack.Reset();
    Result.CallDepth = 0;
}

FTavernScriptEnvironment& UTavernScriptComponent::CurrentEnvironment()
{
    return CallStack.IsEmpty() ? Environment : CallStack.Last().Locals;
}

bool UTavernScriptComponent::Evaluate(const FTavernExpression& Expression, double& Value, FString& Error) const
{
    if (CallStack.IsEmpty()) return Environment.Evaluate(Expression, Value, Error);
    return CallStack.Last().Locals.Evaluate(Expression, Value, Error, &Environment);
}

bool UTavernScriptComponent::IsValidJumpTarget(int32 Index) const
{
    if (Index < 0 || Index > Program.Num()) return false;
    if (CallStack.IsEmpty()) return true;
    const int32 FunctionIndex = CallStack.Last().FunctionIndex;
    return Functions.IsValidIndex(FunctionIndex) && Index >= Functions[FunctionIndex].Entry && Index <= Functions[FunctionIndex].Exit;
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
        case ETavernOpcode::Call:
        {
            if (!Functions.IsValidIndex(Instruction.FunctionIndex)) { Fail(TEXT("Invalid function index.")); return; }
            if (CallStack.Num() >= MaxCallDepth) { Fail(TEXT("Call stack depth limit exceeded (32).")); return; }
            const FTavernFunction& Function = Functions[Instruction.FunctionIndex];
            if (Function.Entry < 0 || Function.Exit >= Program.Num() || Function.Exit < Function.Entry
                || Instruction.Arguments.Num() != Function.Parameters.Num())
            {
                Fail(TEXT("Invalid function signature or body."));
                return;
            }
            FCallFrame Frame;
            Frame.FunctionIndex = Instruction.FunctionIndex;
            Frame.ReturnInstruction = NextInstruction + 1;
            // All arguments resolve in the caller before any new parameter becomes visible.
            for (int32 I = 0; I < Instruction.Arguments.Num(); ++I)
            {
                double Value = 0;
                FString Error;
                if (!Evaluate(Instruction.Arguments[I], Value, Error) || !Frame.Locals.Assign(Function.Parameters[I], Value, Error))
                {
                    Fail(Error);
                    return;
                }
            }
            CallStack.Add(MoveTemp(Frame));
            Result.CallDepth = CallStack.Num();
            NextInstruction = Function.Entry;
            break;
        }
        case ETavernOpcode::FunctionEnter:
        case ETavernOpcode::FunctionExit:
        {
            if (CallStack.IsEmpty() || CallStack.Last().FunctionIndex != Instruction.FunctionIndex
                || !Functions.IsValidIndex(Instruction.FunctionIndex))
            {
                Fail(TEXT("Invalid function frame."));
                return;
            }
            const FTavernFunction& Function = Functions[Instruction.FunctionIndex];
            if (Instruction.Opcode == ETavernOpcode::FunctionEnter)
            {
                if (NextInstruction != Function.Entry) { Fail(TEXT("Invalid function entry.")); return; }
                ++NextInstruction;
            }
            else
            {
                if (NextInstruction != Function.Exit) { Fail(TEXT("Invalid function exit.")); return; }
                const int32 ReturnInstruction = CallStack.Last().ReturnInstruction;
                CallStack.Pop(EAllowShrinking::No);
                Result.CallDepth = CallStack.Num();
                if (!IsValidJumpTarget(ReturnInstruction)) { Fail(TEXT("Invalid function continuation.")); return; }
                NextInstruction = ReturnInstruction;
            }
            break;
        }
        case ETavernOpcode::JumpIfFalse:
        case ETavernOpcode::Jump:
        {
            if (!IsValidJumpTarget(Instruction.JumpTarget))
            {
                Fail(TEXT("Invalid control flow target."));
                return;
            }
            double Condition = 0;
            FString Error;
            if (Instruction.Opcode == ETavernOpcode::JumpIfFalse && !Evaluate(Instruction.X, Condition, Error))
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
            if (!Evaluate(Instruction.X, Value, Error) || !CurrentEnvironment().Assign(Instruction.Variable, Value, Error))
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
            if (!Evaluate(Instruction.X, X, Error) || !Evaluate(Instruction.Y, Y, Error))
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
