#include "TavernScriptComponent.h"
#include "TavernMoveCommand.h"
#include "GameFramework/Actor.h"
#include "Engine/World.h"

UTavernScriptComponent::UTavernScriptComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
}

void UTavernScriptComponent::EnsureCommands()
{
    if (CommandRegistry) return;
    CommandRegistry = MakeUnique<FTavernCommandRegistry>();
    FString Error;
    const bool bMoveRegistered = CommandRegistry->Register(FTavernCommandCatalog::MoveSignature(), MakeTavernMoveCommand(), Error);
    checkf(bMoveRegistered, TEXT("Failed to register move: %s"), *Error);
    CommandDispatcher = MakeUnique<FTavernCommandDispatcher>(*CommandRegistry);
}

bool UTavernScriptComponent::RegisterWorldCommand(const FTavernCommandSignature& Signature,
    TSharedPtr<ITavernWorldCommand> Provider, FString& Error)
{
    check(IsInGameThread());
    if (Result.State == ETavernScriptState::Running) { Error = TEXT("Cannot register commands while a script is running."); return false; }
    EnsureCommands();
    return CommandRegistry->Register(Signature, MoveTemp(Provider), Error);
}

bool UTavernScriptComponent::StartScript(const FString& Source, UObject* RobotTarget)
{
    check(IsInGameThread());
    if (Result.State == ETavernScriptState::Running) return false;
    ResetScript();
    EnsureCommands();
    ActiveInstructionLimit = FMath::Clamp(MaxInstructionsPerRun, 1, 1000000);
    FTavernParseError ParseError;
    if (!FTavernScriptParser::Parse(Source, Program, Functions, ParseError, CommandRegistry->GetCatalog()))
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
    Result.State = ETavernScriptState::Running;
    SetComponentTickEnabled(true);
    return true;
}

void UTavernScriptComponent::DetachTarget()
{
    if (CommandDispatcher) CommandDispatcher->Cancel();
    Target.Reset();
}

void UTavernScriptComponent::StopScript()
{
    check(IsInGameThread());
    if (Result.State != ETavernScriptState::Running) return;
    Result.State = ETavernScriptState::Stopped;
    ClearCallStack();
    bWaitingForCommand = false;
    DetachTarget();
    SetComponentTickEnabled(false);
}

void UTavernScriptComponent::ResetScript()
{
    check(IsInGameThread());
    StopScript();
    DetachTarget();
    SetComponentTickEnabled(false);
    bWaitingForCommand = false;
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
    bWaitingForCommand = false;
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

void UTavernScriptComponent::FailCommand(const FTavernCommandResult& Error)
{
    Result.CommandErrorCode = LexToString(Error.Code);
    Fail(Error.Message);
}

void UTavernScriptComponent::HandleCommandFinished(FTavernCommandResult Outcome)
{
    if (Result.State != ETavernScriptState::Running || !bWaitingForCommand) return;
    bWaitingForCommand = false;
    if (Outcome.Status != ETavernCommandStatus::Succeeded)
    {
        FailCommand(Outcome);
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
    if (!Target.IsValid()) { Fail(TEXT("Robot target was destroyed.")); return; }
    if (bWaitingForCommand) return;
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
        case ETavernOpcode::Command:
        {
            TArray<double, TInlineAllocator<FTavernCommandCatalog::MaxArguments>> Arguments;
            for (const FTavernExpression& Expression : Instruction.Arguments)
            {
                double Value = 0;
                FString Error;
                if (!Evaluate(Expression, Value, Error)) { Fail(Error); return; }
                Arguments.Add(Value);
            }
            FTavernCommandContext Context;
            Context.Target = Target;
            Context.World = GetWorld();
            Context.SourceLine = Instruction.Line;
            Context.FloorZ = FloorZ;
            const FTavernCommandResult CommandResult = CommandDispatcher->Begin(Instruction.Variable, Arguments, Context,
                [Weak = TWeakObjectPtr<UTavernScriptComponent>(this)](FTavernCommandResult Completion)
                {
                    if (UTavernScriptComponent* Script = Weak.Get()) Script->HandleCommandFinished(MoveTemp(Completion));
                });
            if (CommandResult.Status == ETavernCommandStatus::Pending)
            {
                bWaitingForCommand = true;
                return;
            }
            if (CommandResult.Status == ETavernCommandStatus::Failed)
            {
                FailCommand(CommandResult);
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
