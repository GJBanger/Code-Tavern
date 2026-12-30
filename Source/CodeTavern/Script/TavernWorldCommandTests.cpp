#include "TavernWorldCommand.h"
#include "TavernMoveCommand.h"
#include "TavernScriptComponent.h"
#include "TavernScriptTestRobot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace TavernCommandTests
{
/** Test-only transport probe, not a resource/production implementation or default language command. */
class FProbe final : public ITavernWorldCommand
{
public:
    FTavernCommandResult StartResult = FTavernCommandResult::Pending();
    bool bEarly = false;
    bool bCompleteOnCancel = false;
    int32 Begins = 0;
    int32 Cancels = 0;
    TArray<double> LastArguments;
    FTavernCommandContext LastContext;
    TArray<FGuid> RequestIds;
    TArray<FTavernCommandCompletion> Completions;
    virtual FTavernCommandResult Begin(const FTavernCommandContext& Context, TConstArrayView<double> Arguments,
        FTavernCommandCompletion Completion) override
    {
        ++Begins;
        LastContext = Context;
        RequestIds.Add(Context.RequestId);
        LastArguments.Reset();
        LastArguments.Append(Arguments.GetData(), Arguments.Num());
        Completions.Add(MoveTemp(Completion));
        if (bEarly) Complete(Completions.Num() - 1, FTavernCommandResult::Success());
        return StartResult;
    }
    virtual void Cancel() override
    {
        ++Cancels;
        if (bCompleteOnCancel && !Completions.IsEmpty())
            Complete(Completions.Num() - 1, FTavernCommandResult::Failure(ETavernCommandError::Cancelled, TEXT("Test cancellation.")));
    }
    void Complete(int32 Index, FTavernCommandResult Result)
    {
        if (Completions.IsValidIndex(Index) && Completions[Index]) Completions[Index](MoveTemp(Result));
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernCommandRegistrationTest, "CodeTavern.Script.CommandRegistration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernCommandRegistrationTest::RunTest(const FString& Parameters)
{
    using namespace TavernCommandTests;
    FTavernCommandRegistry Registry;
    FString Error;
    TSharedRef<FProbe> Probe = MakeShared<FProbe>();
    const FTavernCommandSignature Signature{TEXT("_test_action"), {TEXT("value")}};
    TestFalse(TEXT("Missing handler rejected"), Registry.Register(Signature, nullptr, Error));
    TestTrue(TEXT("Failure leaves no catalog entry"), Registry.GetCatalog().Find(Signature.Name) == nullptr);
    TestTrue(TEXT("Register numeric action"), Registry.Register(Signature, Probe, Error));
    TestFalse(TEXT("No silent override"), Registry.Register(Signature, Probe, Error));
    TestTrue(TEXT("Registered handler retained"), Registry.Find(Signature.Name).Get() == &Probe.Get());
    TestTrue(TEXT("Case-distinct registration"), Registry.Register({TEXT("_Test_action"), {}}, Probe, Error));
    TestFalse(TEXT("Keyword rejected"), Registry.Register({TEXT("while"), {}}, Probe, Error));
    TestFalse(TEXT("Invalid identifier rejected"), Registry.Register({TEXT("bad-name"), {}}, Probe, Error));
    TestFalse(TEXT("Duplicate argument names rejected"), Registry.Register({TEXT("bad_args"), {TEXT("x"), TEXT("x")}}, Probe, Error));
    FTavernCommandCatalog Defaults = FTavernCommandCatalog::Defaults();
    TestNotNull(TEXT("Only agreed built-in move exists"), Defaults.Find(TEXT("move")));
    TestNull(TEXT("No plant added"), Defaults.Find(TEXT("plant")));
    TestNull(TEXT("No brew added"), Defaults.Find(TEXT("brew")));
    TestNull(TEXT("No harvest added"), Defaults.Find(TEXT("harvest")));
    FTavernCommandCatalog Capacity;
    for (int32 I = 0; I < FTavernCommandCatalog::MaxCommands; ++I)
        TestTrue(TEXT("Catalog capacity"), Capacity.Add({FString::Printf(TEXT("_test_%d"), I), {}}, Error));
    TestFalse(TEXT("Catalog is bounded"), Capacity.Add({TEXT("_test_extra"), {}}, Error));
    FTavernCommandSignature TooMany{TEXT("_test_many"), {}};
    for (int32 I = 0; I <= FTavernCommandCatalog::MaxArguments; ++I) TooMany.Arguments.Add(FString::Printf(TEXT("p%d"), I));
    TestFalse(TEXT("Signature complexity bounded"), Defaults.Add(TooMany, Error));
    TArray<FTavernInstruction> Code;
    TArray<FTavernFunction> Functions;
    FTavernParseError ParseError;
    TestTrue(TEXT("Catalog-only parser extension"), FTavernScriptParser::Parse(
        TEXT("_test_action(1+2)"), Code, Functions, ParseError, Registry.GetCatalog()));
    TestEqual(TEXT("Parser never executes handler"), Probe->Begins, 0);
    if (TestEqual(TEXT("One command instruction"), Code.Num(), 1))
        TestTrue(TEXT("Generic opcode"), Code[0].Opcode == ETavernOpcode::Command);
    TestFalse(TEXT("Wrong arity caught before execution"), FTavernScriptParser::Parse(
        TEXT("if 0:\n    _test_action()"), Code, Functions, ParseError, Registry.GetCatalog()));
    TestEqual(TEXT("Original arity line"), ParseError.Line, 2);
    TestTrue(TEXT("Atomic parser rejection"), Code.IsEmpty());
    TestFalse(TEXT("User functions cannot replace a registered built-in"), FTavernScriptParser::Parse(
        TEXT("def _test_action():\n    x=1"), Code, Functions, ParseError, Registry.GetCatalog()));
    TestFalse(TEXT("Default public language unchanged"), FTavernScriptParser::Parse(TEXT("plant(1)"), Code, ParseError));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernCommandDispatchTest, "CodeTavern.Script.CommandDispatch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernCommandDispatchTest::RunTest(const FString& Parameters)
{
    using namespace TavernCommandTests;
    FTavernCommandRegistry Registry;
    TSharedRef<FProbe> Probe = MakeShared<FProbe>();
    FString Error;
    Registry.Register({TEXT("_test_action"), {TEXT("value")}}, Probe, Error);
    FTavernCommandDispatcher Dispatcher(Registry);
    FTavernCommandContext Context;
    Context.SourceLine = 17;
    const double Values[] = {5};
    int32 Delivered = 0;
    FTavernCommandResult Last;
    auto Callback = [&](FTavernCommandResult Result) { ++Delivered; Last = MoveTemp(Result); };
    TestTrue(TEXT("Unknown command rejected"), Dispatcher.Begin(TEXT("missing"), Values, Context, Callback).Code == ETavernCommandError::Unavailable);
    TestTrue(TEXT("Wrong count rejected"), Dispatcher.Begin(TEXT("_test_action"), {}, Context, Callback).Code == ETavernCommandError::InvalidArguments);
    const double Invalid[] = {std::numeric_limits<double>::infinity()};
    TestTrue(TEXT("Non-finite rejected"), Dispatcher.Begin(TEXT("_test_action"), Invalid, Context, Callback).Code == ETavernCommandError::InvalidArguments);
    TestEqual(TEXT("Bad arguments never reach provider"), Probe->Begins, 0);
    Probe->StartResult = FTavernCommandResult::Success();
    TestTrue(TEXT("Immediate success"), Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback).Status == ETavernCommandStatus::Succeeded);
    TestEqual(TEXT("No completion callback for immediate result"), Delivered, 0);
    Dispatcher.Cancel();
    TestEqual(TEXT("No cancellation of completed action"), Probe->Cancels, 0);
    Probe->StartResult = FTavernCommandResult::Failure(ETavernCommandError::Rejected, TEXT("Test rejection."));
    TestTrue(TEXT("Immediate error mapped"), Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback).Code == ETavernCommandError::Rejected);
    Probe->StartResult = FTavernCommandResult::Pending();
    TestTrue(TEXT("Pending accepted"), Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback).Status == ETavernCommandStatus::Pending);
    TestTrue(TEXT("Context request ID assigned"), Probe->LastContext.RequestId.IsValid());
    TestEqual(TEXT("Context retains source line"), Probe->LastContext.SourceLine, 17);
    TestTrue(TEXT("Second request cannot replace active action"), Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback).Code == ETavernCommandError::Busy);
    const int32 Index = Probe->Completions.Num() - 1;
    Probe->Complete(Index, FTavernCommandResult::Success());
    Probe->Complete(Index, FTavernCommandResult::Success());
    TestEqual(TEXT("Exactly-once delivery"), Delivered, 1);
    TestFalse(TEXT("No longer pending"), Dispatcher.IsPending());
    Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback);
    const int32 Cancelled = Probe->Completions.Num() - 1;
    Probe->bCompleteOnCancel = true;
    Dispatcher.Cancel(); Dispatcher.Cancel();
    TestEqual(TEXT("Cancel is idempotent"), Probe->Cancels, 1);
    TestEqual(TEXT("Synchronous cancelled completion suppressed"), Delivered, 1);
    Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback);
    const int32 NewRequest = Probe->Completions.Num() - 1;
    TestTrue(TEXT("Fresh request identity"), Probe->RequestIds[Cancelled] != Probe->RequestIds[NewRequest]);
    Probe->Complete(Cancelled, FTavernCommandResult::Success());
    TestEqual(TEXT("Old request cannot finish new request"), Delivered, 1);
    TestTrue(TEXT("New request still pending"), Dispatcher.IsPending());
    Probe->Complete(NewRequest, FTavernCommandResult::Failure(ETavernCommandError::Failed, TEXT("Test asynchronous failure.")));
    TestEqual(TEXT("Async failure delivered once"), Delivered, 2);
    TestTrue(TEXT("Async error retained"), Last.Code == ETavernCommandError::Failed);
    Probe->bEarly = true;
    TestTrue(TEXT("Early completion normalized to immediate result"), Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback).Status == ETavernCommandStatus::Succeeded);
    TestEqual(TEXT("Early completion does not reenter caller"), Delivered, 2);
    Probe->bEarly = false;
    Dispatcher.Begin(TEXT("_test_action"), Values, Context, Callback);
    Probe->Complete(Probe->Completions.Num() - 1, FTavernCommandResult::Pending());
    TestTrue(TEXT("Pending cannot be an async terminal result"), Last.Code == ETavernCommandError::ContractViolation);
    TestEqual(TEXT("Invalid pending action cancelled"), Probe->Cancels, 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernMoveAdapterTest, "CodeTavern.Script.MoveCommandAdapter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernMoveAdapterTest::RunTest(const FString& Parameters)
{
    FTavernCommandRegistry Registry;
    FString Error;
    Registry.Register(FTavernCommandCatalog::MoveSignature(), MakeTavernMoveCommand(), Error);
    FTavernCommandDispatcher Dispatcher(Registry);
    TStrongObjectPtr<UTavernScriptTestRobot> Robot(NewObject<UTavernScriptTestRobot>());
    FTavernCommandContext Context;
    Context.Target = Robot.Get(); Context.FloorZ = 17;
    const double Values[] = {200, 10};
    int32 Delivered = 0;
    FTavernCommandResult Last;
    auto Callback = [&](FTavernCommandResult Result) { ++Delivered; Last = MoveTemp(Result); };
    TestTrue(TEXT("Move accepted asynchronously"), Dispatcher.Begin(TEXT("move"), Values, Context, Callback).Status == ETavernCommandStatus::Pending);
    if (TestEqual(TEXT("One existing MoveToPoint call"), Robot->Targets.Num(), 1))
        TestTrue(TEXT("XY and floor Z preserved"), Robot->Targets[0] == FVector(200, 10, 17));
    Robot->Finish(ERobotMoveOutcome::Reached);
    TestEqual(TEXT("OnMoveFinished forwarded"), Delivered, 1);
    TestTrue(TEXT("Reached success"), Last.Status == ETavernCommandStatus::Succeeded);
    Robot->MoveResult = ERobotMoveResult::AlreadyAtGoal;
    TestTrue(TEXT("AlreadyAtGoal succeeds without callback"), Dispatcher.Begin(TEXT("move"), Values, Context, Callback).Status == ETavernCommandStatus::Succeeded);
    TestEqual(TEXT("No fabricated event"), Delivered, 1);
    Robot->MoveResult = ERobotMoveResult::NoNavigation;
    const FTavernCommandResult Rejected = Dispatcher.Begin(TEXT("move"), Values, Context, Callback);
    TestTrue(TEXT("Readiness error mapping"), Rejected.Code == ETavernCommandError::Unavailable);
    TestTrue(TEXT("Legacy diagnostic retained"), Rejected.Message.Contains(TEXT("NoNavigation")));
    Robot->MoveResult = ERobotMoveResult::Started;
    Robot->bPending = true;
    TestTrue(TEXT("Foreign active movement rejected"), Dispatcher.Begin(TEXT("move"), Values, Context, Callback).Code == ETavernCommandError::Busy);
    Dispatcher.Cancel();
    TestEqual(TEXT("Busy never cancels foreign movement"), Robot->StopCalls, 0);
    Robot->bPending = false;
    Dispatcher.Begin(TEXT("move"), Values, Context, Callback);
    Dispatcher.Cancel();
    TestEqual(TEXT("Cancel stops only owned movement"), Robot->StopCalls, 1);
    TestFalse(TEXT("Owned movement stopped"), Robot->bPending);
    TestEqual(TEXT("Synchronous Stopped does not complete cancelled request"), Delivered, 1);
    Dispatcher.Begin(TEXT("move"), Values, Context, Callback);
    Robot->Finish(ERobotMoveOutcome::Failed);
    TestTrue(TEXT("Failed outcome preserved"), Last.Code == ETavernCommandError::Failed);
    Dispatcher.Begin(TEXT("move"), Values, Context, Callback);
    Robot->Finish(ERobotMoveOutcome::Stopped);
    TestTrue(TEXT("External stop is an error"), Last.Code == ETavernCommandError::Cancelled);
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWorldCommandRuntimeTest, "CodeTavern.Script.WorldCommandRuntime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWorldCommandRuntimeTest::RunTest(const FString& Parameters)
{
    using namespace TavernCommandTests;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("World"), World)) return false;
    AActor* Owner = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Owner"), Owner)) { World->DestroyWorld(false); return false; }
    UTavernScriptComponent* Script = NewObject<UTavernScriptComponent>(Owner);
    Script->RegisterComponent();
    TStrongObjectPtr<UTavernScriptTestRobot> Robot(NewObject<UTavernScriptTestRobot>());
    TSharedRef<FProbe> Probe = MakeShared<FProbe>();
    FString Error;
    TestFalse(TEXT("Default move cannot be overridden"), Script->RegisterWorldCommand(FTavernCommandCatalog::MoveSignature(), Probe, Error));
    TestTrue(TEXT("Native opt-in registration"), Script->RegisterWorldCommand({TEXT("_test_action"), {TEXT("value")}}, Probe, Error));
    const FString Source = TEXT("def use(x):\n    _test_action(x+1)\nuse(4)\nafter=9");
    TestTrue(TEXT("Generic command inside user function"), Script->StartScript(Source, Robot.Get()));
    TestFalse(TEXT("Registration frozen for active program"), Script->RegisterWorldCommand({TEXT("_test_late"), {}}, Probe, Error));
    auto Tick = [&]() { Script->TickComponent(.016f, LEVELTICK_All, nullptr); };
    Tick();
    TestEqual(TEXT("Provider executed once"), Probe->Begins, 1);
    if (TestEqual(TEXT("Evaluated numeric arguments"), Probe->LastArguments.Num(), 1))
        TestEqual(TEXT("Local scope argument"), Probe->LastArguments[0], 5.0);
    TestEqual(TEXT("Invocation carries original line"), Probe->LastContext.SourceLine, 2);
    TestEqual(TEXT("User frame suspended"), Script->GetScriptResult().CallDepth, 1);
    const int32 Instructions = Script->GetScriptResult().ExecutedInstructions;
    Tick(); Tick();
    TestEqual(TEXT("Generic async waiting costs no instructions"), Script->GetScriptResult().ExecutedInstructions, Instructions);
    Probe->Complete(0, FTavernCommandResult::Success());
    double Value = 0;
    TestFalse(TEXT("Completion does not recursively run continuation"), Script->GetVariable(TEXT("after"), Value));
    Tick();
    TestTrue(TEXT("Generic command restores caller"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Script->GetVariable(TEXT("after"), Value); TestEqual(TEXT("Continuation value"), Value, 9.0);
    TestTrue(TEXT("Start generic Stop case"), Script->StartScript(Source, Robot.Get())); Tick();
    Probe->bCompleteOnCancel = true;
    Script->StopScript();
    TestTrue(TEXT("Synchronous provider cancellation cannot revive Stop"), Script->GetScriptResult().State == ETavernScriptState::Stopped);
    TestEqual(TEXT("Stop cleared stack"), Script->GetScriptResult().CallDepth, 0);
    const int32 Old = Probe->Completions.Num() - 1;
    TestTrue(TEXT("Start new action after Stop"), Script->StartScript(Source, Robot.Get())); Tick();
    const int32 New = Probe->Completions.Num() - 1;
    Probe->Complete(Old, FTavernCommandResult::Success()); Tick();
    TestEqual(TEXT("Late old completion cannot release new action"), Script->GetScriptResult().CompletedCommands, 0);
    TestTrue(TEXT("New action still running"), Script->GetScriptResult().State == ETavernScriptState::Running);
    Probe->Complete(New, FTavernCommandResult::Failure(ETavernCommandError::Rejected, TEXT("Test domain refusal.")));
    TestTrue(TEXT("Provider failure becomes script error"), Script->GetScriptResult().State == ETavernScriptState::Error);
    TestEqual(TEXT("Async source line retained"), Script->GetScriptResult().Line, 2);
    TestEqual(TEXT("Structured error exposed"), Script->GetScriptResult().CommandErrorCode, FString(TEXT("Rejected")));
    TestEqual(TEXT("Provider diagnostic retained"), Script->GetScriptResult().Message, FString(TEXT("Test domain refusal.")));
    TestTrue(TEXT("Reset case starts"), Script->StartScript(Source, Robot.Get())); Tick();
    const int32 ResetRequest = Probe->Completions.Num() - 1;
    Script->ResetScript();
    Probe->Complete(ResetRequest, FTavernCommandResult::Success()); Tick();
    TestTrue(TEXT("Reset remains idle"), Script->GetScriptResult().State == ETavernScriptState::Idle);
    TestEqual(TEXT("Reset clears structured diagnostic"), Script->GetScriptResult().CommandErrorCode, FString());
    TestFalse(TEXT("Runtime arity still checked before any action"), Script->StartScript(TEXT("move(800,0)\n_test_action()"), Robot.Get()));
    TestEqual(TEXT("No side effects before invalid source rejected"), Robot->Targets.Num(), 0);
    Probe->StartResult = FTavernCommandResult::Success();
    TestTrue(TEXT("Existing loops work with a registered provider"), Script->StartScript(
        TEXT("x=0\nwhile x<3:\n    _test_action(x)\n    x=x+1"), Robot.Get()));
    for (int32 I = 0; I < 16 && Script->GetScriptResult().State == ETavernScriptState::Running; ++I) Tick();
    TestTrue(TEXT("Generic immediate loop completed"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Script->GetVariable(TEXT("x"), Value); TestEqual(TEXT("Loop count"), Value, 3.0);
    Probe->StartResult = FTavernCommandResult::Pending();
    TestTrue(TEXT("Destruction while pending starts"), Script->StartScript(Source, Robot.Get())); Tick();
    const int32 Destroyed = Probe->Completions.Num() - 1;
    Script->ResetScript();
    Script->DestroyComponent();
    Probe->Complete(Destroyed, FTavernCommandResult::Success());
    World->DestroyWorld(false);
    return true;
}
#endif
