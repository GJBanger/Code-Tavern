#include "TavernCodeEditorSession.h"
#include "../Script/TavernScriptTestRobot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/Actor.h"
#include "../World/TavernRobot.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace TavernEditorTests
{
struct FFixture
{
    UWorld* World = nullptr;
    AActor* Owner = nullptr;
    UTavernScriptComponent* Script = nullptr;
    TStrongObjectPtr<UTavernScriptTestRobot> Robot;
    TStrongObjectPtr<UTavernCodeEditorSession> Session;
    FFixture()
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        Owner = World ? World->SpawnActor<AActor>() : nullptr;
        if (!Owner) return;
        Script = NewObject<UTavernScriptComponent>(Owner);
        Script->RegisterComponent();
        Robot.Reset(NewObject<UTavernScriptTestRobot>());
        Session.Reset(NewObject<UTavernCodeEditorSession>());
    }
    ~FFixture()
    {
        if (Script) { Script->ResetScript(); Script->DestroyComponent(); }
        if (World) World->DestroyWorld(false);
    }
    bool Ready() const { return Script && Robot.IsValid() && Session.IsValid(); }
    void Tick() const { Script->TickComponent(.016f, LEVELTICK_All, nullptr); }
    void Drive(int32 MaxTicks = 128) const
    {
        for (int32 I = 0; I < MaxTicks && Script->GetScriptResult().State == ETavernScriptState::Running; ++I) Tick();
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernEditorSessionTest, "CodeTavern.UI.EditorSession",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernEditorSessionTest::RunTest(const FString& Parameters)
{
    using namespace TavernEditorTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    TestFalse(TEXT("Unbound Run rejected"), F.Session->RunSource(TEXT("move(1,0)")));
    TestFalse(TEXT("Unbound Run disabled"), F.Session->GetView().bCanRun);
    TestTrue(TEXT("Unbound view has explanation"), !F.Session->GetView().DiagnosticText.IsEmpty());
    F.Session->Stop();
    TestTrue(TEXT("Connect without auto-running"), F.Session->BindInterpreter(F.Script, F.Robot.Get()));
    TestTrue(TEXT("Idle Run enabled"), F.Session->GetView().bCanRun);
    TestFalse(TEXT("Idle Stop disabled"), F.Session->GetView().bCanStop);
    TestEqual(TEXT("Idle visible"), F.Session->GetView().StateText.ToString(), FString(TEXT("Idle")));
    TestEqual(TEXT("Connection never moves robot"), F.Robot->Targets.Num(), 0);
    TestTrue(TEXT("Run passes current source"), F.Session->RunSource(TEXT("move(200,0)\nmove(400,0)")));
    TestEqual(TEXT("Running visible immediately"), F.Session->GetView().StateText.ToString(), FString(TEXT("Running")));
    TestFalse(TEXT("Running Run disabled"), F.Session->GetView().bCanRun);
    TestTrue(TEXT("Running Stop enabled"), F.Session->GetView().bCanStop);
    F.Tick();
    TestEqual(TEXT("First move issued"), F.Robot->Targets.Num(), 1);
    const int32 Instructions = F.Script->GetScriptResult().ExecutedInstructions;
    TestFalse(TEXT("Repeated Run cannot replace active source"), F.Session->RunSource(TEXT("move(999,0)")));
    TestEqual(TEXT("Repeated Run preserves instruction counter"), F.Script->GetScriptResult().ExecutedInstructions, Instructions);
    F.Session->GetView(); F.Tick();
    TestEqual(TEXT("UI polling does not advance movement"), F.Robot->Targets.Num(), 1);
    F.Robot->Finish(ERobotMoveOutcome::Reached);
    F.Tick();
    if (TestEqual(TEXT("Original second instruction preserved"), F.Robot->Targets.Num(), 2))
        TestEqual(TEXT("Original target"), F.Robot->Targets.Last().X, 400.0);
    F.Robot->Finish(ERobotMoveOutcome::Reached);
    TestEqual(TEXT("Completed visible"), F.Session->GetView().StateText.ToString(), FString(TEXT("Completed")));
    TestTrue(TEXT("Repeated-Run notice disappears when the program ends"), F.Session->GetView().DiagnosticText.IsEmpty());
    F.Session->Stop(); F.Session->Stop();
    TestTrue(TEXT("Stop after Completed is idempotent"), F.Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestTrue(TEXT("Empty program Run accepted"), F.Session->RunSource(TEXT("")));
    TestEqual(TEXT("Empty program completed immediately"), F.Session->GetView().StateText.ToString(), FString(TEXT("Completed")));
    F.Robot->MoveResult = ERobotMoveResult::AlreadyAtGoal;
    TestTrue(TEXT("Existing language accepted through editor"), F.Session->RunSource(
        TEXT("def patrol(n):\n    x=0\n    while x<n:\n        x=x+200\n        if x>=200:\n            move(x,0)\n        else:\n            move(0,0)\npatrol(600)")));
    F.Drive();
    TestTrue(TEXT("Functions/loops/conditions complete"), F.Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestEqual(TEXT("Only existing interpreter executed instructions"), F.Script->GetScriptResult().CompletedCommands, 7);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernEditorDiagnosticsTest, "CodeTavern.UI.EditorDiagnostics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernEditorDiagnosticsTest::RunTest(const FString& Parameters)
{
    using namespace TavernEditorTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Session->BindInterpreter(F.Script, F.Robot.Get());
    TestFalse(TEXT("Syntax error reported immediately"), F.Session->RunSource(TEXT("move(200,0)\nmove(1,)")));
    FTavernCodeEditorView View = F.Session->GetView();
    TestEqual(TEXT("Error label"), View.StateText.ToString(), FString(TEXT("Error")));
    TestEqual(TEXT("Original source line"), View.Result.Line, 2);
    TestTrue(TEXT("Line rendered in diagnostic"), View.DiagnosticText.ToString().Contains(TEXT("Line 2:")));
    TestTrue(TEXT("Interpreter diagnostic rendered"), View.DiagnosticText.ToString().Contains(View.Result.Message));
    TestEqual(TEXT("No partial movement before syntax error"), F.Robot->Targets.Num(), 0);
    TestTrue(TEXT("May edit and Run after Error"), View.bCanRun);
    TestFalse(TEXT("Tabs not silently rewritten"), F.Session->RunSource(TEXT("if 1:\n\tmove(200,0)")));
    TestTrue(TEXT("Tab diagnostic retained"), F.Session->GetView().DiagnosticText.ToString().Contains(TEXT("Tabs")));
    TestFalse(TEXT("Source length limit retained"), F.Session->RunSource(FString::ChrN(FTavernScriptParser::MaxSourceLength + 1, ' ')));
    TestTrue(TEXT("Length diagnostic visible"), F.Session->GetView().Result.Message.Contains(TEXT("65536")));
    TestTrue(TEXT("Runtime error program accepted"), F.Session->RunSource(TEXT("x=1\nx=x/0")));
    F.Tick();
    View = F.Session->GetView();
    TestEqual(TEXT("Runtime error line"), View.Result.Line, 2);
    TestTrue(TEXT("Runtime error visible"), View.DiagnosticText.ToString().Contains(TEXT("Division by zero")));
    F.Robot->MoveResult = ERobotMoveResult::Unreachable;
    TestTrue(TEXT("World error starts asynchronously in runtime"), F.Session->RunSource(TEXT("move(9999,0)")));
    F.Tick();
    View = F.Session->GetView();
    TestEqual(TEXT("World error line"), View.Result.Line, 1);
    TestEqual(TEXT("Structured error preserved"), View.Result.CommandErrorCode, FString(TEXT("Rejected")));
    TestTrue(TEXT("World diagnostic visible"), View.DiagnosticText.ToString().Contains(TEXT("Unreachable")));
    TestTrue(TEXT("Corrected text starts a fresh run"), F.Session->RunSource(TEXT("x=42")));
    F.Tick();
    TestTrue(TEXT("Corrected program completed"), F.Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestTrue(TEXT("Stale error cleared"), F.Session->GetView().DiagnosticText.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernEditorLifecycleTest, "CodeTavern.UI.EditorLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernEditorLifecycleTest::RunTest(const FString& Parameters)
{
    using namespace TavernEditorTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture ready"), F.Ready())) return false;
    F.Session->BindInterpreter(F.Script, F.Robot.Get());
    const FString Source = TEXT("def step(x):\n    move(x,0)\nstep(200)\nmove(400,0)");
    TestTrue(TEXT("Run nested movement"), F.Session->RunSource(Source));
    F.Tick();
    TestTrue(TEXT("Movement pending"), F.Robot->bPending);
    TestFalse(TEXT("Cannot retarget running editor"), F.Session->BindInterpreter(nullptr, nullptr));
    TestTrue(TEXT("Retarget refusal still permits Stop"), F.Session->GetView().bCanStop);
    F.Session->Stop();
    TestEqual(TEXT("Stopped visible immediately"), F.Session->GetView().StateText.ToString(), FString(TEXT("Stopped")));
    TestFalse(TEXT("Stop cancelled movement"), F.Robot->bPending);
    const int32 Stops = F.Robot->StopCalls;
    F.Session->Stop();
    TestEqual(TEXT("Repeated Stop does not cancel twice"), F.Robot->StopCalls, Stops);
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Tick();
    TestTrue(TEXT("Late callback cannot revive stopped source"), F.Script->GetScriptResult().State == ETavernScriptState::Stopped);
    TestEqual(TEXT("No second movement after Stop"), F.Robot->Targets.Num(), 1);
    TestTrue(TEXT("Run after Stop"), F.Session->RunSource(TEXT("x=1")));
    F.Tick();
    TestTrue(TEXT("Fresh run completes"), F.Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestFalse(TEXT("Invalid interface target cannot Run"), F.Session->BindInterpreter(F.Script, F.Owner));
    TestFalse(TEXT("Invalid target disables Run"), F.Session->GetView().bCanRun);
    TestTrue(TEXT("Invalid target explained"), F.Session->GetView().DiagnosticText.ToString().Contains(TEXT("IRobotControl")));
    F.Session->BindInterpreter(F.Script, F.Robot.Get());
    TestTrue(TEXT("New wait starts"), F.Session->RunSource(TEXT("move(200,0)"))); F.Tick();
    // Simulate target disappearance; explicit target must not fall back to component owner.
    F.Robot.Reset();
    CollectGarbage(RF_NoFlags);
    TestTrue(TEXT("A live interpreter can still be stopped after target loss"), F.Session->GetView().bCanStop);
    F.Session->Stop();
    F.Script->DestroyComponent();
    TestFalse(TEXT("Destroyed interpreter disables Run"), F.Session->GetView().bCanRun);
    F.Session->Stop();
    F.Script = nullptr;
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernRobotMapAuditTest, "CodeTavern.UI.RobotMapAudit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernRobotMapAuditTest::RunTest(const FString& Parameters)
{
    // Read-only inventory: no BeginPlay, navigation rebuild, Blueprint modification or package save.
    UWorld* Map = LoadObject<UWorld>(nullptr, TEXT("/Game/Maps/L_RobotTest.L_RobotTest"));
    if (!TestNotNull(TEXT("Configured /Game/Maps/L_RobotTest loads"), Map) || !Map->PersistentLevel) return false;
    int32 Robots = 0;
    int32 Components = 0;
    for (AActor* Actor : Map->PersistentLevel->Actors)
    {
        if (!IsValid(Actor)) continue;
        if (Actor->IsA<ATavernRobot>())
        {
            ++Robots;
            TArray<UTavernScriptComponent*> Scripts;
            Actor->GetComponents(Scripts);
            Components += Scripts.Num();
            AddInfo(FString::Printf(TEXT("Robot %s (%s), script components=%d"), *Actor->GetName(), *Actor->GetClass()->GetPathName(), Scripts.Num()));
        }
    }
    AddInfo(FString::Printf(TEXT("Read-only map inventory: robots=%d, robot script components=%d. No widget asset was created."), Robots, Components));
    TestTrue(TEXT("Existing map contains a TavernRobot"), Robots > 0);
    return true;
}
#endif
