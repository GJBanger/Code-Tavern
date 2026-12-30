#include "TavernScriptComponent.h"
#include "TavernScriptTestRobot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace TavernWhileTests
{
struct FFixture
{
    UWorld* World = nullptr;
    UTavernScriptComponent* Script = nullptr;
    TStrongObjectPtr<UTavernScriptTestRobot> Robot;
    FFixture()
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
        if (!Owner) return;
        Script = NewObject<UTavernScriptComponent>(Owner);
        Script->RegisterComponent();
        Robot.Reset(NewObject<UTavernScriptTestRobot>());
    }
    ~FFixture()
    {
        if (Script) { Script->ResetScript(); Script->DestroyComponent(); }
        if (World) World->DestroyWorld(false);
    }
    bool Ready() const { return Script && Robot.IsValid(); }
    void Tick() const { Script->TickComponent(.016f, LEVELTICK_All, nullptr); }
    void Drive(int32 MaxTicks = 256) const
    {
        // Bounded synthetic ticks; this test helper never waits for real navigation.
        for (int32 I = 0; I < MaxTicks && Script->GetScriptResult().State == ETavernScriptState::Running; ++I) Tick();
    }
    bool Start(const FString& Source) const { return Script->StartScript(Source, Robot.Get()); }
    bool Is(ETavernScriptState State) const { return Script->GetScriptResult().State == State; }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWhileSyntaxTest, "CodeTavern.Script.WhileSyntax",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWhileSyntaxTest::RunTest(const FString& Parameters)
{
    TArray<FTavernInstruction> Code;
    FTavernParseError Error;
    TestTrue(TEXT("Three-iteration program parses"), FTavernScriptParser::Parse(
        TEXT("x=0\r\n\r\nwhile x<600:\r    x=x+200\n    move(x,0)\ny=x"), Code, Error));
    int32 BackEdges = 0;
    for (int32 I = 0; I < Code.Num(); ++I)
    {
        if (Code[I].Opcode != ETavernOpcode::Jump && Code[I].Opcode != ETavernOpcode::JumpIfFalse) continue;
        TestTrue(TEXT("Jump target in bounds"), Code[I].JumpTarget >= 0 && Code[I].JumpTarget <= Code.Num());
        if (Code[I].Opcode == ETavernOpcode::Jump && Code[I].JumpTarget < I)
        {
            ++BackEdges;
            TestEqual(TEXT("Back edge source line"), Code[I].Line, 3);
            TestTrue(TEXT("Loop returns to condition"), Code[Code[I].JumpTarget].Opcode == ETavernOpcode::JumpIfFalse);
        }
    }
    TestEqual(TEXT("One loop back edge"), BackEdges, 1);
    struct FBad { const TCHAR* Source; int32 Line; };
    const FBad Bad[] = {
        {TEXT("while 1\n    x=1"), 1}, {TEXT("while 1:"), 1}, {TEXT("while 1:\n\n"), 1},
        {TEXT("while 1:\nx=1"), 1}, {TEXT("while 1:\n  x=1"), 2},
        {TEXT("while 1:\n        x=1"), 2}, {TEXT("while 1:\n\tx=1"), 2},
        {TEXT("while 1:\n    x=1\n  y=2"), 3}, {TEXT("while :\n    x=1"), 1},
        {TEXT("while 1: x=1"), 1}, {TEXT("while 0:\n    x=(1+"), 2},
        {TEXT("while 0:\n    x=1\nelse:\n    x=2"), 3},
        {TEXT("While 1:\n    x=1"), 1}, {TEXT("for 1:\n    x=1"), 1},
        {TEXT("while 1:\n    break"), 2}, {TEXT("while 1:\n    continue"), 2}
    };
    for (const FBad& Case : Bad)
    {
        TestFalse(Case.Source, FTavernScriptParser::Parse(Case.Source, Code, Error));
        TestEqual(TEXT("Original source line"), Error.Line, Case.Line);
        TestFalse(TEXT("Diagnostic"), Error.Message.IsEmpty());
        TestTrue(TEXT("No partial program"), Code.IsEmpty());
    }
    FString Deep;
    for (int32 I = 0; I < FTavernScriptParser::MaxBlockDepth; ++I)
        Deep += FString::ChrN(I * 4, ' ') + (I % 2 ? TEXT("if 1:\n") : TEXT("while 0:\n"));
    TestTrue(TEXT("Shared if/while nesting boundary accepted"), FTavernScriptParser::Parse(
        Deep + FString::ChrN(FTavernScriptParser::MaxBlockDepth * 4, ' ') + TEXT("x=1"), Code, Error));
    TestFalse(TEXT("Shared nesting overflow rejected"), FTavernScriptParser::Parse(
        Deep + FString::ChrN(FTavernScriptParser::MaxBlockDepth * 4, ' ') + TEXT("while 0:\n")
        + FString::ChrN((FTavernScriptParser::MaxBlockDepth + 1) * 4, ' ') + TEXT("x=1"), Code, Error));
    TestEqual(TEXT("Nesting diagnostic line"), Error.Line, 17);
    FString Large;
    for (int32 I = 0; I < 1366; ++I) Large += TEXT("while 0:\n    x=1\n");
    TestFalse(TEXT("Compiled limit includes back edges"), FTavernScriptParser::Parse(Large, Code, Error));
    TestTrue(TEXT("Compiled limit is atomic"), Code.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWhileTest, "CodeTavern.Script.While",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWhileTest::RunTest(const FString& Parameters)
{
    using namespace TavernWhileTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Script->MaxOperationsPerTick = 1;
    TestTrue(TEXT("Start three asynchronous iterations"), F.Start(TEXT("x=0\nwhile x<600:\n    x=x+200\n    move(x,0)\nafter=x+1")));
    for (int32 Iteration = 1; Iteration <= 3; ++Iteration)
    {
        for (int32 Tick = 0; Tick < 8 && !F.Robot->bPending; ++Tick) F.Tick();
        TestTrue(TEXT("Movement started"), F.Robot->bPending);
        TestEqual(TEXT("One move per iteration"), F.Robot->Targets.Num(), Iteration);
        if (F.Robot->Targets.Num() == Iteration)
            TestEqual(TEXT("Recomputed target"), F.Robot->Targets.Last().X, double(Iteration * 200));
        const int32 Instructions = F.Script->GetScriptResult().ExecutedInstructions;
        for (int32 Tick = 0; Tick < 3; ++Tick) F.Tick();
        TestEqual(TEXT("Waiting costs no instructions"), F.Script->GetScriptResult().ExecutedInstructions, Instructions);
        TestEqual(TEXT("No next movement while waiting"), F.Robot->Targets.Num(), Iteration);
        F.Robot->Finish(ERobotMoveOutcome::Reached);
        TestEqual(TEXT("Completion callback does not dispatch"), F.Robot->Targets.Num(), Iteration);
    }
    F.Drive();
    TestTrue(TEXT("Program completes after final condition"), F.Is(ETavernScriptState::Completed));
    TestEqual(TEXT("Three iterations and continuation counted"), F.Script->GetScriptResult().CompletedCommands, 8);
    TestEqual(TEXT("Full instruction count including conditions/back edges"), F.Script->GetScriptResult().ExecutedInstructions, 15);
    double Value = 0;
    TestTrue(TEXT("Continuation assigned"), F.Script->GetVariable(TEXT("after"), Value));
    TestEqual(TEXT("Continuation sees final environment"), Value, 601.0);
    const int32 Moves = F.Robot->Targets.Num();
    TestTrue(TEXT("Zero iterations"), F.Start(TEXT("x=0\nwhile x:\n    move(missing,0)\n    x=1/0\nafter=7")));
    F.Drive();
    TestTrue(TEXT("Zero loop completes"), F.Is(ETavernScriptState::Completed));
    TestEqual(TEXT("No movement in skipped body"), F.Robot->Targets.Num(), Moves);
    F.Script->GetVariable(TEXT("after"), Value); TestEqual(TEXT("Zero-loop continuation"), Value, 7.0);
    TestTrue(TEXT("While in if and if in while"), F.Start(TEXT("x=0\nif 1:\n    while x<3:\n        if x==1:\n            y=10\n        else:\n            y=20\n        x=x+1\nelse:\n    x=99\nafter=x")));
    F.Drive();
    TestTrue(TEXT("Mixed blocks complete"), F.Is(ETavernScriptState::Completed));
    F.Script->GetVariable(TEXT("x"), Value); TestEqual(TEXT("Mixed iterations"), Value, 3.0);
    F.Script->GetVariable(TEXT("y"), Value); TestEqual(TEXT("Reevaluated branch"), Value, 20.0);
    TestTrue(TEXT("Nested loops"), F.Start(TEXT("i=0\nsum=0\nwhile i<2:\n    j=0\n    while j<3:\n        sum=sum+1\n        j=j+1\n    i=i+1\nafter=sum")));
    F.Drive();
    TestTrue(TEXT("Nested loops complete"), F.Is(ETavernScriptState::Completed));
    F.Script->GetVariable(TEXT("after"), Value); TestEqual(TEXT("Nested continuation"), Value, 6.0);
    TestTrue(TEXT("Condition error on re-evaluation"), F.Start(TEXT("x=2\nwhile 1/x:\n    x=x-1\nafter=1")));
    F.Drive();
    TestTrue(TEXT("Reevaluation errors"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Condition error source line"), F.Script->GetScriptResult().Line, 2);
    TestTrue(TEXT("Division diagnosis"), F.Script->GetScriptResult().Message.Contains(TEXT("Division by zero")));
    TestFalse(TEXT("No continuation after error"), F.Script->GetVariable(TEXT("after"), Value));
    TestFalse(TEXT("Invalid body rejected before movement"), F.Start(TEXT("move(800,0)\nwhile 0:\n    x=(")));
    TestEqual(TEXT("No calls before syntax rejection"), F.Robot->Targets.Num(), Moves);
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWhileLimitsTest, "CodeTavern.Script.WhileLimits",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWhileLimitsTest::RunTest(const FString& Parameters)
{
    using namespace TavernWhileTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Script->MaxOperationsPerTick = 4;
    F.Script->MaxInstructionsPerRun = 17;
    TestTrue(TEXT("Infinite assignment loop starts"), F.Start(TEXT("while 1:\n    x=1")));
    F.Tick();
    TestTrue(TEXT("Infinite loop yields after one tick"), F.Is(ETavernScriptState::Running));
    TestEqual(TEXT("Tick budget includes repeated condition and back edge"), F.Script->GetScriptResult().ExecutedInstructions, 4);
    F.Drive(16);
    TestTrue(TEXT("Infinite loop bounded"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Total budget exact"), F.Script->GetScriptResult().ExecutedInstructions, 17);
    TestEqual(TEXT("Limit line points to next source instruction"), F.Script->GetScriptResult().Line, 1);
    TestTrue(TEXT("Limit diagnosis"), F.Script->GetScriptResult().Message.Contains(TEXT("Total instruction limit exceeded (17)")));
    const FTavernScriptResult Failed = F.Script->GetScriptResult();
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestEqual(TEXT("Error cannot be revived by late completion"), F.Script->GetScriptResult().ExecutedInstructions, Failed.ExecutedInstructions);
    TestTrue(TEXT("Error retained"), F.Is(ETavernScriptState::Error));
    F.Robot->MoveResult = ERobotMoveResult::AlreadyAtGoal;
    TestTrue(TEXT("Instant-move loop starts"), F.Start(TEXT("while 1:\n    move(0,0)")));
    F.Tick();
    TestEqual(TEXT("Instant move still yields"), F.Script->GetScriptResult().ExecutedInstructions, 4);
    F.Drive(16);
    TestTrue(TEXT("Instant-move infinite loop bounded"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Instant total exact"), F.Script->GetScriptResult().ExecutedInstructions, 17);
    TestEqual(TEXT("Instant moves counted as instructions"), F.Robot->Targets.Num(), 6);
    TestEqual(TEXT("Instant moves counted as commands"), F.Script->GetScriptResult().CompletedCommands, 6);
    F.Script->MaxInstructionsPerRun = 1;
    TestTrue(TEXT("Exact last instruction starts"), F.Start(TEXT("x=1")));
    F.Drive();
    TestTrue(TEXT("Exact limit completes successfully"), F.Is(ETavernScriptState::Completed));
    TestTrue(TEXT("Straight-line code also bounded"), F.Start(TEXT("x=1\ny=2")));
    F.Drive();
    TestTrue(TEXT("Second instruction exceeds budget"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Straight-line limit source line"), F.Script->GetScriptResult().Line, 2);
    double Value = 0;
    TestFalse(TEXT("Instruction beyond limit not executed"), F.Script->GetVariable(TEXT("y"), Value));
    F.Script->MaxInstructionsPerRun = 7;
    TestTrue(TEXT("Snapshot test starts"), F.Start(TEXT("while 1:\n    x=1")));
    F.Script->MaxInstructionsPerRun = 1000;
    F.Drive(16);
    TestTrue(TEXT("Changing property cannot extend active run"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Snapshot honored"), F.Script->GetScriptResult().ExecutedInstructions, 7);
    F.Script->MaxInstructionsPerRun = 0;
    TestTrue(TEXT("Zero cannot disable total limit"), F.Start(TEXT("while 1:\n    x=1")));
    F.Drive();
    TestEqual(TEXT("Total lower clamp"), F.Script->GetScriptResult().ExecutedInstructions, 1);
    TestTrue(TEXT("Clamped total still errors"), F.Is(ETavernScriptState::Error));
    F.Script->MaxInstructionsPerRun = 1000;
    F.Script->MaxOperationsPerTick = 0;
    TestTrue(TEXT("Tick lower clamp test"), F.Start(TEXT("while 1:\n    x=1")));
    F.Tick();
    TestEqual(TEXT("At least one step per tick"), F.Script->GetScriptResult().ExecutedInstructions, 1);
    F.Script->ResetScript();
    F.Script->MaxOperationsPerTick = MAX_int32;
    TestTrue(TEXT("Tick upper clamp test"), F.Start(TEXT("while 1:\n    x=1")));
    F.Tick();
    TestEqual(TEXT("At most 256 steps per tick"), F.Script->GetScriptResult().ExecutedInstructions, 256);
    F.Script->StopScript();
    F.Script->MaxInstructionsPerRun = 17;
    F.Script->MaxOperationsPerTick = 4;
    F.Robot->MoveResult = ERobotMoveResult::Started;
    TestTrue(TEXT("Fresh run after stop"), F.Start(TEXT("move(1,0)")));
    F.Tick();
    const int32 BeforeWait = F.Script->GetScriptResult().ExecutedInstructions;
    for (int32 I = 0; I < 32; ++I) F.Tick();
    TestTrue(TEXT("Waiting does not exhaust budget"), F.Is(ETavernScriptState::Running));
    TestEqual(TEXT("Waiting counter unchanged"), F.Script->GetScriptResult().ExecutedInstructions, BeforeWait);
    F.Robot->Finish(ERobotMoveOutcome::Reached);
    TestTrue(TEXT("Waited move completes"), F.Is(ETavernScriptState::Completed));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWhileLifecycleTest, "CodeTavern.Script.WhileLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWhileLifecycleTest::RunTest(const FString& Parameters)
{
    using namespace TavernWhileTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    const FString Loop = TEXT("x=0\nwhile x<3:\n    x=x+1\n    move(x,0)\nafter=1");
    TestTrue(TEXT("Stop before first instruction"), F.Start(Loop));
    F.Script->StopScript(); F.Tick();
    TestTrue(TEXT("Stopped before condition"), F.Is(ETavernScriptState::Stopped));
    TestEqual(TEXT("No instructions on initial stop"), F.Script->GetScriptResult().ExecutedInstructions, 0);
    F.Script->MaxOperationsPerTick = 1;
    TestTrue(TEXT("Start stop between instructions"), F.Start(Loop));
    F.Tick(); F.Tick();
    F.Script->StopScript(); F.Tick();
    double Value = 0;
    F.Script->GetVariable(TEXT("x"), Value); TestEqual(TEXT("Stop before body"), Value, 0.0);
    F.Script->ResetScript();
    TestTrue(TEXT("Reset idle"), F.Is(ETavernScriptState::Idle));
    TestEqual(TEXT("Reset operation counter"), F.Script->GetScriptResult().ExecutedInstructions, 0);
    F.Script->MaxOperationsPerTick = 16;
    TestTrue(TEXT("Start for stop while moving"), F.Start(Loop));
    F.Tick();
    TestTrue(TEXT("Waiting for first move"), F.Robot->bPending);
    const int32 Calls = F.Robot->Targets.Num();
    F.Script->StopScript();
    TestTrue(TEXT("Stop state survives synchronous Stopped event"), F.Is(ETavernScriptState::Stopped));
    TestFalse(TEXT("Own move canceled"), F.Robot->bPending);
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Late event does not revive stopped loop"), F.Is(ETavernScriptState::Stopped));
    TestEqual(TEXT("No late move after Stop"), F.Robot->Targets.Num(), Calls);
    TestTrue(TEXT("Start for Reset while waiting"), F.Start(Loop));
    F.Tick();
    TestTrue(TEXT("Moving before Reset"), F.Robot->bPending);
    F.Script->ResetScript();
    TestFalse(TEXT("Reset canceled own movement"), F.Robot->bPending);
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Late event does not revive reset loop"), F.Is(ETavernScriptState::Idle));
    TestFalse(TEXT("Reset clears environment"), F.Script->GetVariable(TEXT("x"), Value));
    TestEqual(TEXT("Counter cleared"), F.Script->GetScriptResult().ExecutedInstructions, 0);
    TestTrue(TEXT("New run after reset"), F.Start(TEXT("x=42")));
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Drive();
    TestTrue(TEXT("New assignment run completes normally"), F.Is(ETavernScriptState::Completed));
    F.Script->GetVariable(TEXT("x"), Value); TestEqual(TEXT("Old callback does not advance new run"), Value, 42.0);
    TestTrue(TEXT("Start failed movement"), F.Start(Loop));
    F.Tick();
    F.Robot->Finish(ERobotMoveOutcome::Failed);
    TestTrue(TEXT("Failed move errors"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Move failure source line"), F.Script->GetScriptResult().Line, 4);
    const int32 FailedCalls = F.Robot->Targets.Num();
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Failure remains terminal"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("No next iteration after failure"), F.Robot->Targets.Num(), FailedCalls);
    F.Script->MaxInstructionsPerRun = 4;
    TestTrue(TEXT("Last budget step may start a move"), F.Start(Loop));
    F.Tick();
    TestTrue(TEXT("Move waits even at total budget"), F.Robot->bPending);
    F.Robot->Finish(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Next back edge exceeds budget"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Budget error uses while source line"), F.Script->GetScriptResult().Line, 2);
    TestEqual(TEXT("No instructions beyond cap"), F.Script->GetScriptResult().ExecutedInstructions, 4);
    return true;
}
#endif
