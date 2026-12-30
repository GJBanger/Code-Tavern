#include "TavernScriptComponent.h"
#include "TavernScriptTestRobot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace TavernFunctionTests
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
        Robot->MoveResult = ERobotMoveResult::AlreadyAtGoal;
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
        for (int32 I = 0; I < MaxTicks && Script->GetScriptResult().State == ETavernScriptState::Running; ++I) Tick();
    }
    bool Start(const FString& Source) const { return Script->StartScript(Source, Robot.Get()); }
    bool Is(ETavernScriptState State) const { return Script->GetScriptResult().State == State; }
    void Clear() const { Script->ResetScript(); Robot->Targets.Reset(); }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernFunctionsSyntaxTest, "CodeTavern.Script.FunctionsSyntax",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernFunctionsSyntaxTest::RunTest(const FString& Parameters)
{
    TArray<FTavernInstruction> Code;
    TArray<FTavernFunction> Functions;
    FTavernParseError Error;
    TestTrue(TEXT("Forward call and declaration"), FTavernScriptParser::Parse(
        TEXT("step(1+2,4)\r\ndef step(x,y):\r    move(x,y)\n"), Code, Functions, Error));
    TestEqual(TEXT("One definition"), Functions.Num(), 1);
    if (Functions.Num() == 1 && Code.Num() > 0)
    {
        const FTavernFunction& Function = Functions[0];
        TestEqual(TEXT("Resolved forward call"), Code[0].FunctionIndex, 0);
        TestEqual(TEXT("Function source line"), Function.Line, 2);
        TestEqual(TEXT("Two parameters"), Function.Parameters.Num(), 2);
        TestTrue(TEXT("Entry opcode"), Code[Function.Entry].Opcode == ETavernOpcode::FunctionEnter);
        TestTrue(TEXT("Implicit exit opcode"), Code[Function.Exit].Opcode == ETavernOpcode::FunctionExit);
    }
    struct FBad { const TCHAR* Source; int32 Line; };
    const FBad Bad[] = {
        {TEXT("def move(x,y):\n    x=1"), 1}, {TEXT("def if():\n    x=1"), 1},
        {TEXT("def 123():\n    x=1"), 1}, {TEXT("def bad-name():\n    x=1"), 1},
        {TEXT("def f(x,x):\n    x=1"), 1}, {TEXT("def f(move):\n    x=1"), 1},
        {TEXT("def f(x=1):\n    x=1"), 1}, {TEXT("def f(x,):\n    x=1"), 1},
        {TEXT("def f()\n    x=1"), 1}, {TEXT("def f():"), 1},
        {TEXT("def f():\n  x=1"), 2}, {TEXT("def f():\n\tx=1"), 2},
        {TEXT("def outer():\n    def inner():\n        x=1"), 2},
        {TEXT("if 0:\n    def f():\n        x=1"), 2},
        {TEXT("def f():\n    x=1\ndef f():\n    x=2"), 3},
        {TEXT("move(800,0)\nmissing()"), 2},
        {TEXT("if 0:\n    missing()"), 2},
        {TEXT("f()\ndef f(x):\n    x=1"), 1},
        {TEXT("def f():\n    x=1\nf(1)"), 3},
        {TEXT("def f(x):\n    x=1\nf(x=1)"), 3},
        {TEXT("def f(x):\n    x=1\nf(1,)"), 3},
        {TEXT("def f():\n    x=1\nx=f()"), 3},
        {TEXT("def return():\n    x=1"), 1}, {TEXT("def f(global):\n    x=1"), 1},
        {TEXT("def f():\n    return"), 2}, {TEXT("global x"), 1},
        {TEXT("def f():\n    nonlocal x"), 2}, {TEXT("class F:"), 1}
    };
    for (const FBad& Case : Bad)
    {
        TestFalse(Case.Source, FTavernScriptParser::Parse(Case.Source, Code, Functions, Error));
        TestEqual(TEXT("Original diagnostic line"), Error.Line, Case.Line);
        TestFalse(TEXT("Has diagnostic"), Error.Message.IsEmpty());
        TestTrue(TEXT("No partially compiled code"), Code.IsEmpty());
        TestTrue(TEXT("No partially accepted definitions"), Functions.IsEmpty());
    }
    TestTrue(TEXT("Names are case-sensitive"), FTavernScriptParser::Parse(
        TEXT("def f():\n    x=1\ndef F():\n    x=2\nf()\nF()"), Code, Functions, Error));
    TestTrue(TEXT("Previously valid numeric identifiers remain compatible"), FTavernScriptParser::Parse(
        TEXT("return=1\nglobal=2\nnonlocal=3\nclass=4\nbreak=5\ncontinue=6"), Code, Functions, Error));
    TestFalse(TEXT("Unknown case variant"), FTavernScriptParser::Parse(
        TEXT("def f():\n    x=1\nF()"), Code, Functions, Error));
    FString Many;
    for (int32 I = 0; I < FTavernScriptParser::MaxFunctions; ++I)
        Many += FString::Printf(TEXT("def f%d():\n    x=1\n"), I);
    TestTrue(TEXT("64 functions accepted"), FTavernScriptParser::Parse(Many, Code, Functions, Error));
    TestFalse(TEXT("65th function rejected"), FTavernScriptParser::Parse(Many + TEXT("def extra():\n    x=1"), Code, Functions, Error));
    FString Names, Values;
    for (int32 I = 0; I < FTavernScriptParser::MaxParameters; ++I)
    {
        if (I) { Names += TEXT(","); Values += TEXT(","); }
        Names += FString::Printf(TEXT("p%d"), I); Values += TEXT("1");
    }
    TestTrue(TEXT("16 parameters accepted"), FTavernScriptParser::Parse(
        TEXT("def f(") + Names + TEXT("):\n    x=1\nf(") + Values + TEXT(")"), Code, Functions, Error));
    TestFalse(TEXT("17 parameters rejected"), FTavernScriptParser::Parse(
        TEXT("def f(") + Names + TEXT(",extra):\n    x=1"), Code, Functions, Error));
    TestFalse(TEXT("17 arguments rejected"), FTavernScriptParser::Parse(
        TEXT("def f(") + Names + TEXT("):\n    x=1\nf(") + Values + TEXT(",1)"), Code, Functions, Error));
    TestFalse(TEXT("Name length limit"), FTavernScriptParser::Parse(
        TEXT("def ") + FString::ChrN(65, 'x') + TEXT("():\n    x=1"), Code, Functions, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernFunctionsTest, "CodeTavern.Script.Functions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernFunctionsTest::RunTest(const FString& Parameters)
{
    using namespace TavernFunctionTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    auto Run = [&](const FString& Source)
    {
        F.Clear();
        TestTrue(TEXT("Program accepted"), F.Start(Source));
        F.Drive();
        TestTrue(TEXT("Program completed"), F.Is(ETavernScriptState::Completed));
        TestEqual(TEXT("Stack empty at completion"), F.Script->GetScriptResult().CallDepth, 0);
    };
    Run(TEXT("def unused():\n    move(missing,0)"));
    TestEqual(TEXT("Declaration does not execute body"), F.Robot->Targets.Num(), 0);
    TestEqual(TEXT("Declaration skip costs one instruction"), F.Script->GetScriptResult().ExecutedInstructions, 1);
    Run(TEXT("def step(x,y):\n    move(x,y)\nstep(200,0)\nstep(400,0)\nstep(600,0)"));
    TestEqual(TEXT("Three repeated calls"), F.Robot->Targets.Num(), 3);
    if (F.Robot->Targets.Num() == 3)
        for (int32 I = 0; I < 3; ++I) TestEqual(TEXT("Parameter target"), F.Robot->Targets[I].X, double((I + 1) * 200));
    TestEqual(TEXT("Calls/entries/exits all charged"), F.Script->GetScriptResult().ExecutedInstructions, 13);
    TestEqual(TEXT("Only moves counted as completed commands"), F.Script->GetScriptResult().CompletedCommands, 3);
    Run(TEXT("home()\ndef home():\n    move(0,0)\nafter=7"));
    TestEqual(TEXT("Zero-argument forward call"), F.Robot->Targets.Num(), 1);
    double Value = 0;
    TestTrue(TEXT("Continuation after call"), F.Script->GetVariable(TEXT("after"), Value));
    TestEqual(TEXT("Continuation value"), Value, 7.0);
    Run(TEXT("def multi(a,b,c):\n    move(a+b,c)\nx=2\nmulti(x*3,4+1,(8-2)/2)"));
    if (TestEqual(TEXT("Multi-argument call"), F.Robot->Targets.Num(), 1))
    {
        TestEqual(TEXT("Argument expressions"), F.Robot->Targets[0].X, 11.0);
        TestEqual(TEXT("Third parameter"), F.Robot->Targets[0].Y, 3.0);
    }
    Run(TEXT("def inner(v):\n    move(v+1,0)\ndef outer(v):\n    inner(v*2)\n    move(v,1)\nouter(3)\nafter=9"));
    if (TestEqual(TEXT("Nested calls"), F.Robot->Targets.Num(), 2))
    {
        TestEqual(TEXT("Inner receives caller-local argument"), F.Robot->Targets[0].X, 7.0);
        TestEqual(TEXT("Caller context restored"), F.Robot->Targets[1].X, 3.0);
    }
    Run(TEXT("def patrol(distance):\n    x=0\n    while x<distance:\n        x=x+200\n        if x<400:\n            move(x,0)\n        else:\n            move(x,100)\npatrol(600)\npatrol(200)\nmove(0,0)"));
    if (TestEqual(TEXT("While and branches within repeated function"), F.Robot->Targets.Num(), 5))
    {
        TestEqual(TEXT("Third iteration"), F.Robot->Targets[2].X, 600.0);
        TestEqual(TEXT("Fresh locals on repeated call"), F.Robot->Targets[3].X, 200.0);
        TestEqual(TEXT("Global continuation move"), F.Robot->Targets[4].X, 0.0);
    }
    Run(TEXT("def optional():\n    if 0:\n        move(missing,0)\noptional()\nafter=1"));
    TestEqual(TEXT("Branch targeting implicit exit"), F.Robot->Targets.Num(), 0);
    Run(TEXT("def countdown(n):\n    if n>0:\n        countdown(n-1)\n    move(n,0)\ncountdown(3)"));
    if (TestEqual(TEXT("Finite recursion unwinds"), F.Robot->Targets.Num(), 4))
        for (int32 I = 0; I < 4; ++I) TestEqual(TEXT("Each frame retains parameter"), F.Robot->Targets[I].X, double(I));
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernFunctionScopesTest, "CodeTavern.Script.FunctionScopes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernFunctionScopesTest::RunTest(const FString& Parameters)
{
    using namespace TavernFunctionTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    auto Run = [&](const FString& Source)
    {
        F.Clear();
        TestTrue(TEXT("Scope program accepted"), F.Start(Source));
        F.Drive();
    };
    double Value = 0;
    Run(TEXT("x=100\ndef local(x):\n    x=x+1\n    temp=3\n    move(x,temp)\nlocal(10)\nlocal(20)\nmove(x,0)"));
    TestTrue(TEXT("Local calls complete"), F.Is(ETavernScriptState::Completed));
    if (TestEqual(TEXT("Local moves"), F.Robot->Targets.Num(), 3))
    {
        TestEqual(TEXT("First local assignment"), F.Robot->Targets[0].X, 11.0);
        TestEqual(TEXT("Fresh parameter on second call"), F.Robot->Targets[1].X, 21.0);
        TestEqual(TEXT("Global x unchanged"), F.Robot->Targets[2].X, 100.0);
    }
    TestFalse(TEXT("Local does not leak into globals"), F.Script->GetVariable(TEXT("temp"), Value));
    Run(TEXT("base=5\ndef use(v):\n    move(base+v,0)\nuse(2)\nbase=10\nuse(2)"));
    if (TestEqual(TEXT("Global lookup calls"), F.Robot->Targets.Num(), 2))
    {
        TestEqual(TEXT("Reads current global"), F.Robot->Targets[0].X, 7.0);
        TestEqual(TEXT("Reads changed global"), F.Robot->Targets[1].X, 12.0);
    }
    Run(TEXT("x=10\ndef shadow():\n    x=x+1\n    move(x,0)\nshadow()\nmove(x,0)"));
    if (TestEqual(TEXT("Shadowing calls"), F.Robot->Targets.Num(), 2))
    {
        TestEqual(TEXT("Read global before first local assignment"), F.Robot->Targets[0].X, 11.0);
        TestEqual(TEXT("Assignment remained local"), F.Robot->Targets[1].X, 10.0);
    }
    Run(TEXT("x=7\ndef child():\n    move(x,0)\ndef parent():\n    x=99\n    child()\nparent()"));
    if (TestEqual(TEXT("Lexical global fallback call"), F.Robot->Targets.Num(), 1))
        TestEqual(TEXT("Caller locals are not searched"), F.Robot->Targets[0].X, 7.0);
    Run(TEXT("def child():\n    move(secret,0)\ndef parent():\n    secret=99\n    child()\nparent()"));
    TestTrue(TEXT("Missing global is a scope error"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Scope error body line"), F.Script->GetScriptResult().Line, 2);
    TestTrue(TEXT("Scope diagnostic"), F.Script->GetScriptResult().Message.Contains(TEXT("Unknown variable: secret")));
    TestEqual(TEXT("Error clears all frames"), F.Script->GetScriptResult().CallDepth, 0);
    Run(TEXT("x=3\ny=4\ndef pair(x,y):\n    move(x,y)\npair(y,x)"));
    if (TestEqual(TEXT("Caller arguments"), F.Robot->Targets.Num(), 1))
    {
        TestEqual(TEXT("First argument"), F.Robot->Targets[0].X, 4.0);
        TestEqual(TEXT("Second argument sees caller, not new parameter"), F.Robot->Targets[0].Y, 3.0);
    }
    Run(TEXT("def isolated(mode):\n    if mode:\n        temp=9\n    move(temp,0)\nisolated(1)\nisolated(0)"));
    TestTrue(TEXT("Second call cannot read first call locals"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Fresh locals error line"), F.Script->GetScriptResult().Line, 4);
    TestEqual(TEXT("Only first call moved"), F.Robot->Targets.Num(), 1);
    Run(TEXT("def f(p):\n    move(p,0)\nf(missing)"));
    TestEqual(TEXT("Argument error reported at call site"), F.Script->GetScriptResult().Line, 3);
    TestTrue(TEXT("Argument error state"), F.Is(ETavernScriptState::Error));
    Run(TEXT("def broken():\n    x=1/0\nbroken()"));
    TestTrue(TEXT("Body arithmetic error"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Body error source line"), F.Script->GetScriptResult().Line, 2);
    Run(TEXT("def f():\n    if 0:\n        bad=missing\nx=1\nf()"));
    TestTrue(TEXT("Unselected local error is not evaluated"), F.Is(ETavernScriptState::Completed));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernFunctionLimitsTest, "CodeTavern.Script.FunctionLimits",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernFunctionLimitsTest::RunTest(const FString& Parameters)
{
    using namespace TavernFunctionTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Script->MaxOperationsPerTick = 1;
    auto Recurse = [&](const FString& Source, int32 ErrorLine)
    {
        F.Clear();
        TestTrue(TEXT("Recursion parses"), F.Start(Source));
        int32 Peak = 0;
        for (int32 I = 0; I < 512 && F.Is(ETavernScriptState::Running); ++I)
        {
            const int32 Before = F.Script->GetScriptResult().ExecutedInstructions;
            F.Tick();
            const FTavernScriptResult Result = F.Script->GetScriptResult();
            TestEqual(TEXT("Recursion yields one operation per tick"), Result.ExecutedInstructions - Before, 1);
            Peak = FMath::Max(Peak, Result.CallDepth);
        }
        TestTrue(TEXT("Recursion terminates with Error"), F.Is(ETavernScriptState::Error));
        TestEqual(TEXT("Reached configured stack depth"), Peak, UTavernScriptComponent::MaxCallDepth);
        TestEqual(TEXT("Recursion call source line"), F.Script->GetScriptResult().Line, ErrorLine);
        TestTrue(TEXT("Stack limit diagnosis"), F.Script->GetScriptResult().Message.Contains(TEXT("Call stack depth limit exceeded (32)")));
        TestEqual(TEXT("Error releases every frame"), F.Script->GetScriptResult().CallDepth, 0);
    };
    Recurse(TEXT("def recurse():\n    recurse()\nrecurse()"), 2);
    Recurse(TEXT("def a():\n    b()\ndef b():\n    a()\na()"), 4);
    for (int32 Limit = 1; Limit <= 5; ++Limit)
    {
        F.Clear();
        F.Script->MaxInstructionsPerRun = Limit;
        TestTrue(TEXT("Budget program accepted"), F.Start(TEXT("def f():\n    local=1\nf()")));
        F.Drive();
        TestEqual(TEXT("Definition/call/entry/body/exit all count"), F.Script->GetScriptResult().ExecutedInstructions, Limit);
        TestTrue(TEXT("Exact final exit succeeds; earlier caps fail"), F.Is(Limit == 5 ? ETavernScriptState::Completed : ETavernScriptState::Error));
        TestEqual(TEXT("Terminal stack empty"), F.Script->GetScriptResult().CallDepth, 0);
        if (Limit < 5)
        {
            const int32 Lines[] = {3, 1, 2, 1};
            TestEqual(TEXT("Limit diagnostic source line"), F.Script->GetScriptResult().Line, Lines[Limit - 1]);
        }
    }
    F.Clear();
    F.Script->MaxInstructionsPerRun = 17;
    F.Script->MaxOperationsPerTick = 4;
    TestTrue(TEXT("Infinite loop inside function starts"), F.Start(TEXT("def spin():\n    while 1:\n        x=1\nspin()")));
    F.Drive();
    TestTrue(TEXT("Total budget protects function body"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Function total cap exact"), F.Script->GetScriptResult().ExecutedInstructions, 17);
    F.Clear();
    F.Script->MaxInstructionsPerRun = 100000;
    FString Full = TEXT("def full(p):\n");
    for (int32 I = 0; I < FTavernScriptEnvironment::MaxVariables; ++I)
        Full += FString::Printf(TEXT("    v%d=%d\n"), I, I);
    Full += TEXT("full(1)");
    TestTrue(TEXT("Local variable capacity checked at execution"), F.Start(Full));
    F.Drive();
    TestTrue(TEXT("Local capacity error"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Parameter counts toward local limit"), F.Script->GetScriptResult().Line, 65);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernFunctionLifecycleTest, "CodeTavern.Script.FunctionLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernFunctionLifecycleTest::RunTest(const FString& Parameters)
{
    using namespace TavernFunctionTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Robot->MoveResult = ERobotMoveResult::Started;
    const FString Source = TEXT("def step(x):\n    move(x,0)\n    move(x+1,0)\ndef outer(x):\n    step(x)\n    move(x+2,0)\nouter(200)\nafter=9");
    TestTrue(TEXT("Asynchronous function starts"), F.Start(Source));
    F.Tick();
    TestTrue(TEXT("Inner frame awaits movement"), F.Robot->bPending);
    TestEqual(TEXT("Two frames suspended"), F.Script->GetScriptResult().CallDepth, 2);
    const int32 Before = F.Script->GetScriptResult().ExecutedInstructions;
    F.Tick(); F.Tick();
    TestEqual(TEXT("Waiting does not dispatch"), F.Script->GetScriptResult().ExecutedInstructions, Before);
    TestEqual(TEXT("Only first move while waiting"), F.Robot->Targets.Num(), 1);
    for (int32 I = 0; I < 3; ++I)
    {
        TestTrue(TEXT("Awaiting each function movement"), F.Robot->bPending);
        TestEqual(TEXT("One movement at a time"), F.Robot->Targets.Num(), I + 1);
        if (F.Robot->Targets.Num() == I + 1)
            TestEqual(TEXT("Retained local argument"), F.Robot->Targets.Last().X, double(200 + I));
        F.Robot->Finish(ERobotMoveOutcome::Reached);
        TestEqual(TEXT("Callback never executes next instruction"), F.Robot->Targets.Num(), I + 1);
        F.Tick();
    }
    TestTrue(TEXT("Restored main context completes"), F.Is(ETavernScriptState::Completed));
    double Value = 0;
    F.Script->GetVariable(TEXT("after"), Value); TestEqual(TEXT("Main continuation"), Value, 9.0);
    F.Clear();
    TestTrue(TEXT("Stop inside nested function"), F.Start(Source));
    F.Tick(); F.Script->StopScript();
    TestFalse(TEXT("Stop canceled pending move"), F.Robot->bPending);
    TestTrue(TEXT("Stop state retained across synchronous event"), F.Is(ETavernScriptState::Stopped));
    TestEqual(TEXT("Stop discards frames"), F.Script->GetScriptResult().CallDepth, 0);
    const int32 Calls = F.Robot->Targets.Num();
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Late event cannot revive stopped function"), F.Is(ETavernScriptState::Stopped));
    TestEqual(TEXT("No next move after Stop"), F.Robot->Targets.Num(), Calls);
    TestTrue(TEXT("Reset inside nested function"), F.Start(Source));
    F.Tick(); F.Script->ResetScript();
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Reset remains idle"), F.Is(ETavernScriptState::Idle));
    TestFalse(TEXT("Reset canceled movement"), F.Robot->bPending);
    TestEqual(TEXT("Reset discards stack"), F.Script->GetScriptResult().CallDepth, 0);
    TestEqual(TEXT("Reset clears counters"), F.Script->GetScriptResult().ExecutedInstructions, 0);
    TestFalse(TEXT("Reset clears declarations"), F.Start(TEXT("step(1)")));
    TestTrue(TEXT("Fresh program starts"), F.Start(TEXT("after=42")));
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Drive();
    TestTrue(TEXT("New program unaffected by old callback"), F.Is(ETavernScriptState::Completed));
    F.Script->GetVariable(TEXT("after"), Value); TestEqual(TEXT("Fresh global value"), Value, 42.0);
    F.Clear();
    TestTrue(TEXT("Failed move inside function starts"), F.Start(Source));
    F.Tick(); F.Robot->Finish(ERobotMoveOutcome::Failed);
    TestTrue(TEXT("Move failure errors"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Move failure reports body line"), F.Script->GetScriptResult().Line, 2);
    TestEqual(TEXT("Failure discards all frames"), F.Script->GetScriptResult().CallDepth, 0);
    const int32 FailedCalls = F.Robot->Targets.Num();
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestEqual(TEXT("No continuation after failure"), F.Robot->Targets.Num(), FailedCalls);
    F.Clear();
    F.Script->MaxOperationsPerTick = 1;
    TestTrue(TEXT("Stop before function entry"), F.Start(TEXT("def f():\n    x=1\nf()")));
    F.Tick(); F.Tick();
    TestEqual(TEXT("Call frame pushed before entry"), F.Script->GetScriptResult().CallDepth, 1);
    const int32 Stops = F.Robot->StopCalls;
    F.Script->StopScript(); F.Tick();
    TestTrue(TEXT("Stopped before entry"), F.Is(ETavernScriptState::Stopped));
    TestEqual(TEXT("No movement to cancel before entry"), F.Robot->StopCalls, Stops);
    F.Clear();
    TestTrue(TEXT("Reset before implicit exit"), F.Start(TEXT("def f():\n    x=1\nf()")));
    F.Tick(); F.Tick(); F.Tick(); F.Tick();
    TestEqual(TEXT("Body complete, frame still present"), F.Script->GetScriptResult().CallDepth, 1);
    F.Script->ResetScript(); F.Tick();
    TestTrue(TEXT("Reset prevents implicit exit continuation"), F.Is(ETavernScriptState::Idle));
    F.Script->MaxOperationsPerTick = 16;
    F.Script->MaxInstructionsPerRun = 4;
    TestTrue(TEXT("Waiting at last authorized instruction"), F.Start(TEXT("def f():\n    move(1,0)\nf()")));
    F.Tick();
    TestTrue(TEXT("Authorized function move pending"), F.Robot->bPending);
    F.Tick();
    TestTrue(TEXT("Waiting itself does not exceed limit"), F.Is(ETavernScriptState::Running));
    F.Robot->Finish(ERobotMoveOutcome::Reached); F.Tick();
    TestTrue(TEXT("Implicit exit must pay budget"), F.Is(ETavernScriptState::Error));
    TestEqual(TEXT("Implicit exit diagnostic uses definition line"), F.Script->GetScriptResult().Line, 1);
    return true;
}
#endif
