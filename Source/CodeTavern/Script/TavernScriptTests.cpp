#include "TavernScriptParser.h"
#include "TavernScriptComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "../World/TavernRobot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernParserTest, "CodeTavern.Script.Parser",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernParserTest::RunTest(const FString& Parameters)
{
    TArray<FTavernInstruction> Code;
    FTavernParseError Error;
    TestTrue(TEXT("Three commands"), FTavernScriptParser::Parse(TEXT("move(800, 0)\nmove(800, 500)\nmove(0, 0)"), Code, Error));
    TestEqual(TEXT("Instruction count"), Code.Num(), 3);
    if (Code.Num() == 3)
    {
        FTavernScriptEnvironment Environment;
        FString Message;
        double Value = 0;
        TestTrue(TEXT("Evaluate literal"), Environment.Evaluate(Code[1].Arguments[1], Value, Message));
        TestEqual(TEXT("Second y"), Value, 500.0);
        TestEqual(TEXT("Third line"), Code[2].Line, 3);
    }
    TestTrue(TEXT("Whitespace, signs, fractions, mixed newlines"),
        FTavernScriptParser::Parse(TEXT("\r\nmove\t(-.5, +12.)\rmove(0.25, -3)\n"), Code, Error));
    if (Code.Num() == 2)
    {
        FTavernScriptEnvironment Environment;
        FString Message;
        double Value = 0;
        TestTrue(TEXT("Evaluate signed fraction"), Environment.Evaluate(Code[0].Arguments[0], Value, Message));
        TestEqual(TEXT("Signed fraction"), Value, -0.5);
        TestEqual(TEXT("CR line number"), Code[1].Line, 3);
    }
    TestTrue(TEXT("Empty source"), FTavernScriptParser::Parse(TEXT(" \r\n\n"), Code, Error));
    TestEqual(TEXT("Empty instructions"), Code.Num(), 0);
    const TCHAR* Invalid[] = {
        TEXT("move(1)"), TEXT("move(1 2)"), TEXT("move(1,2,3)"), TEXT("move(1,2"),
        TEXT("move(1,2);"), TEXT("move(1,2) move(3,4)"), TEXT("Move(1,2)"),
        TEXT("move(nan,0)"), TEXT("move(inf,0)"), TEXT("move(1e3,0)"), TEXT("move(+,0)"),
        TEXT("move(.,0)"), TEXT("move(1,\n2)"), TEXT("while True:"),
        TEXT("import os"), TEXT("move(1,2) # comment")
    };
    for (const TCHAR* Text : Invalid)
    {
        TestFalse(FString::Printf(TEXT("Reject %s"), Text), FTavernScriptParser::Parse(Text, Code, Error));
        TestTrue(TEXT("Has error line"), Error.Line > 0);
        TestFalse(TEXT("Has diagnostic"), Error.Message.IsEmpty());
        TestTrue(TEXT("No partial program"), Code.IsEmpty());
    }
    TestFalse(TEXT("Error after valid command"), FTavernScriptParser::Parse(TEXT("move(0,0)\n\nunknown(1,2)"), Code, Error));
    TestEqual(TEXT("Original source line"), Error.Line, 3);
    TestTrue(TEXT("Atomic parsing"), Code.IsEmpty());
    const TCHAR* WrongCase[] = { TEXT("Move"), TEXT("MOVE"), TEXT("mOve"), TEXT("movE") };
    for (const TCHAR* Name : WrongCase)
    {
        const FString Source = FString::Printf(TEXT("move(0,0)\r\n\r\n%s(1,2)"), Name);
        TestFalse(FString::Printf(TEXT("Reject case variant %s after valid command"), Name),
            FTavernScriptParser::Parse(Source, Code, Error));
        TestEqual(TEXT("Case error preserves source line"), Error.Line, 3);
        TestFalse(TEXT("Case error has diagnostic"), Error.Message.IsEmpty());
        TestTrue(TEXT("Case error discards entire program"), Code.IsEmpty());
    }
    TestFalse(TEXT("Bounded source"), FTavernScriptParser::Parse(FString::ChrN(FTavernScriptParser::MaxSourceLength + 1, ' '), Code, Error));
    TestFalse(TEXT("Numeric overflow"), FTavernScriptParser::Parse(TEXT("move(") + FString::ChrN(400, '9') + TEXT(",0)"), Code, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernScriptLifecycleTest, "CodeTavern.Script.Lifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernScriptLifecycleTest::RunTest(const FString& Parameters)
{
    UTavernScriptComponent* Script = NewObject<UTavernScriptComponent>();
    TestTrue(TEXT("Initially idle"), Script->GetScriptResult().State == ETavernScriptState::Idle);
    TestTrue(TEXT("Empty program requires no robot"), Script->StartScript(TEXT("\n"), nullptr));
    TestTrue(TEXT("Empty completed"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Script->StopScript();
    TestTrue(TEXT("Stop completed is idempotent"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestFalse(TEXT("Syntax failure"), Script->StartScript(TEXT("\nmove(1,)"), nullptr));
    TestEqual(TEXT("Syntax line"), Script->GetScriptResult().Line, 2);
    TestTrue(TEXT("Error state"), Script->GetScriptResult().State == ETavernScriptState::Error);
    TestFalse(TEXT("Missing target"), Script->StartScript(TEXT("\nmove(1,2)"), nullptr));
    TestEqual(TEXT("Game error line"), Script->GetScriptResult().Line, 2);
    TestFalse(TEXT("Diagnostic"), Script->GetScriptResult().Message.IsEmpty());
    Script->ResetScript();
    TestTrue(TEXT("Reset idle"), Script->GetScriptResult().State == ETavernScriptState::Idle);
    TestEqual(TEXT("Reset line"), Script->GetScriptResult().Line, 0);
    TestTrue(TEXT("Reset message"), Script->GetScriptResult().Message.IsEmpty());
    TestTrue(TEXT("Restart after error"), Script->StartScript(TEXT(""), nullptr));
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernExpressionsTest, "CodeTavern.Script.Expressions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernExpressionsTest::RunTest(const FString& Parameters)
{
    FTavernScriptEnvironment Environment;
    TArray<FTavernInstruction> Code;
    FTavernParseError Error;
    FString Message;
    auto Evaluate = [&](const FString& Text, double Expected)
    {
        if (!TestTrue(Text + TEXT(" parses"), FTavernScriptParser::Parse(TEXT("value = ") + Text, Code, Error))) return;
        double Value = 0;
        TestTrue(Text + TEXT(" evaluates"), Environment.Evaluate(Code[0].X, Value, Message));
        TestEqual(Text + TEXT(" result"), Value, Expected);
    };
    Evaluate(TEXT("2 + 3 * 4"), 14);
    Evaluate(TEXT("(2 + 3) * 4"), 20);
    Evaluate(TEXT("20 / 2 / 2"), 5);
    Evaluate(TEXT("10 - 3 - 2"), 5);
    Evaluate(TEXT("--1 + +-2"), -1);
    Evaluate(TEXT("-(2 + 3) * +4"), -20);
    Evaluate(TEXT("1/2 + .25"), .75);
    TestTrue(TEXT("Assign x"), Environment.Assign(TEXT("x"), 400, Message));
    TestTrue(TEXT("Assign case-distinct X"), Environment.Assign(TEXT("X"), 2, Message));
    Evaluate(TEXT("x + X"), 402);
    TestTrue(TEXT("Expression compiled once"), FTavernScriptParser::Parse(TEXT("move(x + 1, 0)"), Code, Error));
    double Value = 0;
    TestTrue(TEXT("First evaluation"), Environment.Evaluate(Code[0].Arguments[0], Value, Message));
    TestEqual(TEXT("Initial environment"), Value, 401.0);
    Environment.Assign(TEXT("x"), 800, Message);
    TestTrue(TEXT("Reevaluation"), Environment.Evaluate(Code[0].Arguments[0], Value, Message));
    TestEqual(TEXT("No parser substitution"), Value, 801.0);
    const TCHAR* RuntimeErrors[] = { TEXT("missing"), TEXT("1 / 0"), TEXT("1 / -0"), TEXT("1 / (2-2)") };
    for (const TCHAR* Text : RuntimeErrors)
    {
        if (TestTrue(TEXT("Runtime failure is valid syntax"), FTavernScriptParser::Parse(FString(TEXT("x = ")) + Text, Code, Error)))
        {
            TestFalse(Text, Environment.Evaluate(Code[0].X, Value, Message));
            TestFalse(TEXT("Evaluation diagnostic"), Message.IsEmpty());
        }
    }
    const FString Huge = FString::ChrN(200, '9');
    if (TestTrue(TEXT("Finite operands parse"), FTavernScriptParser::Parse(TEXT("x = ") + Huge + TEXT(" * ") + Huge, Code, Error)))
    {
        TestFalse(TEXT("Overflow is a runtime error"), Environment.Evaluate(Code[0].X, Value, Message));
        TestFalse(TEXT("Overflow diagnostic"), Message.IsEmpty());
    }
    Environment.Reset();
    for (int32 I = 0; I < FTavernScriptEnvironment::MaxVariables; ++I)
        TestTrue(TEXT("Variable capacity"), Environment.Assign(FString::Printf(TEXT("v%d"), I), I, Message));
    TestFalse(TEXT("Variable limit"), Environment.Assign(TEXT("extra"), 0, Message));
    TestTrue(TEXT("Reassign at capacity"), Environment.Assign(TEXT("v0"), 10, Message));
    Environment.Reset();
    TestFalse(TEXT("Reset clears variables"), Environment.Find(TEXT("v0"), Value));
    const TCHAR* BadSyntax[] = { TEXT("x ="), TEXT("x = 1 +"), TEXT("x = (2"), TEXT("x = 2 ** 3"),
        TEXT("x = 'text'"), TEXT("x = 1 2"), TEXT("x == 2"), TEXT("move = 2"), TEXT("if = 1"), TEXT("x = f(1)") };
    for (const TCHAR* Text : BadSyntax)
    {
        TestFalse(Text, FTavernScriptParser::Parse(FString(TEXT("move(0,0)\n")) + Text, Code, Error));
        TestEqual(TEXT("Syntax line"), Error.Line, 2);
        TestTrue(TEXT("Atomic syntax rejection"), Code.IsEmpty());
    }
    TestFalse(TEXT("Nesting bound"), FTavernScriptParser::Parse(TEXT("x = ") + FString::ChrN(40, '(') + TEXT("1") + FString::ChrN(40, ')'), Code, Error));
    FString Complex = TEXT("x = 1");
    for (int32 I = 0; I < 128; ++I) Complex += TEXT("+1");
    TestFalse(TEXT("Expression term bound"), FTavernScriptParser::Parse(Complex, Code, Error));
    TestFalse(TEXT("Identifier bound"), FTavernScriptParser::Parse(FString::ChrN(65, 'x') + TEXT("=1"), Code, Error));
    FString LongProgram;
    for (int32 I = 0; I <= FTavernScriptParser::MaxInstructions; ++I) LongProgram += TEXT("x=1\n");
    TestFalse(TEXT("Instruction bound"), FTavernScriptParser::Parse(LongProgram, Code, Error));
    TestTrue(TEXT("Instruction limit atomic"), Code.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernVariablesTest, "CodeTavern.Script.Variables",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernVariablesTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world"), World)) return false;
    ATavernRobot* Robot = World->SpawnActor<ATavernRobot>();
    if (!TestNotNull(TEXT("Robot"), Robot)) { World->DestroyWorld(false); return false; }
    UTavernScriptComponent* Script = NewObject<UTavernScriptComponent>(Robot);
    Script->RegisterComponent();
    Script->MaxOperationsPerTick = 1;
    auto Tick = [&]() { Script->TickComponent(0.016f, LEVELTICK_All, nullptr); };
    double Value = 0;
    TestTrue(TEXT("Start assignments"), Script->StartScript(TEXT("x=400\ny=200\nx=x+400"), Robot));
    TestFalse(TEXT("No eager assignment"), Script->GetVariable(TEXT("x"), Value));
    Tick();
    TestEqual(TEXT("Assignment consumes tick budget"), Script->GetScriptResult().CompletedCommands, 1);
    TestTrue(TEXT("x exists"), Script->GetVariable(TEXT("x"), Value));
    TestEqual(TEXT("First x"), Value, 400.0);
    TestFalse(TEXT("Second assignment not executed"), Script->GetVariable(TEXT("y"), Value));
    Tick(); Tick();
    TestTrue(TEXT("Assignment completion"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Script->GetVariable(TEXT("x"), Value);
    TestEqual(TEXT("Runtime reassignment"), Value, 800.0);
    TestTrue(TEXT("Start runtime failure"), Script->StartScript(TEXT("x=1\nx=x/(1-1)\ny=3"), Robot));
    Tick(); Tick();
    TestTrue(TEXT("Division error state"), Script->GetScriptResult().State == ETavernScriptState::Error);
    TestEqual(TEXT("Division error line"), Script->GetScriptResult().Line, 2);
    Script->GetVariable(TEXT("x"), Value);
    TestEqual(TEXT("Failed assignment preserves old value"), Value, 1.0);
    TestFalse(TEXT("Execution stops on error"), Script->GetVariable(TEXT("y"), Value));
    TestTrue(TEXT("Unknown move argument accepted until runtime"), Script->StartScript(TEXT("x=1\nmove(missing,0)"), Robot));
    Tick(); Tick();
    TestEqual(TEXT("Move expression error line"), Script->GetScriptResult().Line, 2);
    TestTrue(TEXT("Unknown variable diagnosis"), Script->GetScriptResult().Message.Contains(TEXT("Unknown variable")));
    TestTrue(TEXT("Stop test starts"), Script->StartScript(TEXT("x=1\nx=2"), Robot));
    Tick(); Script->StopScript(); Tick();
    Script->GetVariable(TEXT("x"), Value);
    TestEqual(TEXT("Stopped assignment does not execute"), Value, 1.0);
    Script->ResetScript();
    TestFalse(TEXT("Reset environment"), Script->GetVariable(TEXT("x"), Value));
    TestTrue(TEXT("Fresh run"), Script->StartScript(TEXT("x=x+1"), Robot));
    Tick();
    TestTrue(TEXT("No environment leaks across runs"), Script->GetScriptResult().State == ETavernScriptState::Error);
    FString Many;
    for (int32 I = 0; I <= FTavernScriptEnvironment::MaxVariables; ++I) Many += FString::Printf(TEXT("v%d=%d\n"), I, I);
    TestTrue(TEXT("Capacity checked at runtime"), Script->StartScript(Many, Robot));
    for (int32 I = 0; I <= FTavernScriptEnvironment::MaxVariables; ++I) Tick();
    TestTrue(TEXT("Variable capacity error"), Script->GetScriptResult().State == ETavernScriptState::Error);
    TestEqual(TEXT("Variable capacity line"), Script->GetScriptResult().Line, 65);
    Script->ResetScript();
    Script->DestroyComponent();
    World->DestroyWorld(false);
    return true;
}
#endif

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernConditionsSyntaxTest, "CodeTavern.Script.ConditionsSyntax",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernConditionsSyntaxTest::RunTest(const FString& Parameters)
{
    TArray<FTavernInstruction> Code;
    FTavernParseError Error;
    FTavernScriptEnvironment Environment;
    FString Message;
    struct FComparison { const TCHAR* Text; double Expected; };
    const FComparison Comparisons[] = {
        {TEXT("2 == 2"), 1}, {TEXT("2 == 3"), 0}, {TEXT("2 != 3"), 1}, {TEXT("2 != 2"), 0},
        {TEXT("2 < 3"), 1}, {TEXT("2 < 2"), 0}, {TEXT("2 <= 2"), 1}, {TEXT("3 <= 2"), 0},
        {TEXT("3 > 2"), 1}, {TEXT("2 > 2"), 0}, {TEXT("2 >= 2"), 1}, {TEXT("1 >= 2"), 0},
        {TEXT("2 + 3 * 4 == 14"), 1}, {TEXT("1 < 2 + 3"), 1}, {TEXT("(1 < 2) + 4"), 5},
        {TEXT("-2 * 3 < -5"), 1}, {TEXT("(1 < 2) == 1"), 1}
    };
    for (const FComparison& Case : Comparisons)
    {
        if (!TestTrue(Case.Text, FTavernScriptParser::Parse(FString(TEXT("x=")) + Case.Text, Code, Error))) continue;
        double Value = 0;
        TestTrue(TEXT("Evaluate comparison"), Environment.Evaluate(Code[0].X, Value, Message));
        TestEqual(Case.Text, Value, Case.Expected);
    }
    TestTrue(TEXT("Nested blocks and mixed newlines"), FTavernScriptParser::Parse(
        TEXT("x=1\r\nif x:\r\n    if x>0:\r        y=2\n    else:\n        y=3\nelse:\n    y=4\nz=5"), Code, Error));
    for (int32 I = 0; I < Code.Num(); ++I)
        if (Code[I].Opcode == ETavernOpcode::Jump || Code[I].Opcode == ETavernOpcode::JumpIfFalse)
            TestTrue(TEXT("Forward jump in program bounds"), Code[I].JumpTarget > I && Code[I].JumpTarget <= Code.Num());
    struct FBad { const TCHAR* Source; int32 Line; };
    const FBad Bad[] = {
        {TEXT("if 1\n    x=1"), 1}, {TEXT("if 1:"), 1}, {TEXT("if 1:\n\n"), 1},
        {TEXT("if 1:\nx=1"), 1}, {TEXT("if 1:\n    x=1\nelse:"), 3},
        {TEXT("else:\n    x=1"), 1}, {TEXT("if 1:\n    x=1\nelse\n    x=2"), 3},
        {TEXT("if 1:\n    x=1\nelse x:\n    x=2"), 3},
        {TEXT("if 1:\n    x=1\nelse:\n    x=2\nelse:\n    x=3"), 5},
        {TEXT("if 1:\n        x=1"), 2}, {TEXT("if 1:\n  x=1"), 2},
        {TEXT("    x=1"), 1}, {TEXT("if 1:\n\tx=1"), 2}, {TEXT("if 1:\n    \tx=1"), 2},
        {TEXT("if 1:\n    if 1:\n        x=1\n      y=2"), 4},
        {TEXT("if 1: x=1"), 1}, {TEXT("if 1:\n    x=1\ny=2\nelse:\n    x=3"), 4},
        {TEXT("if 0:\n    x=(1+\nelse:\n    x=2"), 2},
        {TEXT("if 1 < 2 < 3:\n    x=1"), 1}, {TEXT("if 1 = 2:\n    x=1"), 1},
        {TEXT("if 1 ! 2:\n    x=1"), 1}, {TEXT("for 1:\n    x=1"), 1}
    };
    for (const FBad& Case : Bad)
    {
        TestFalse(Case.Source, FTavernScriptParser::Parse(Case.Source, Code, Error));
        TestEqual(TEXT("Original syntax line"), Error.Line, Case.Line);
        TestFalse(TEXT("Diagnostic"), Error.Message.IsEmpty());
        TestTrue(TEXT("Atomic rejection"), Code.IsEmpty());
    }
    FString Deep;
    for (int32 I = 0; I < FTavernScriptParser::MaxBlockDepth; ++I)
        Deep += FString::ChrN(I * 4, ' ') + TEXT("if 1:\n");
    const FString AtLimit = Deep + FString::ChrN(FTavernScriptParser::MaxBlockDepth * 4, ' ') + TEXT("x=1");
    TestTrue(TEXT("Maximum nesting accepted"), FTavernScriptParser::Parse(AtLimit, Code, Error));
    Deep += FString::ChrN(FTavernScriptParser::MaxBlockDepth * 4, ' ') + TEXT("if 1:\n")
        + FString::ChrN((FTavernScriptParser::MaxBlockDepth + 1) * 4, ' ') + TEXT("x=1");
    TestFalse(TEXT("Nesting overflow rejected"), FTavernScriptParser::Parse(Deep, Code, Error));
    TestEqual(TEXT("Nesting error line"), Error.Line, FTavernScriptParser::MaxBlockDepth + 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernConditionsTest, "CodeTavern.Script.Conditions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernConditionsTest::RunTest(const FString& Parameters)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("World"), World)) return false;
    ATavernRobot* Robot = World->SpawnActor<ATavernRobot>();
    if (!TestNotNull(TEXT("Robot"), Robot)) { World->DestroyWorld(false); return false; }
    UTavernScriptComponent* Script = NewObject<UTavernScriptComponent>(Robot);
    Script->RegisterComponent();
    Script->MaxOperationsPerTick = 1;
    auto Tick = [&]() { Script->TickComponent(.016f, LEVELTICK_All, nullptr); };
    auto Run = [&](const FString& Source)
    {
        const bool Started = Script->StartScript(Source, Robot);
        TestTrue(TEXT("Program accepted"), Started);
        // Bounded test driver, not a wait loop on navigation.
        for (int32 I = 0; Started && I < 256 && Script->GetScriptResult().State == ETavernScriptState::Running; ++I) Tick();
    };
    auto Variable = [&](const TCHAR* Name, double Expected)
    {
        double Value = 0;
        TestTrue(Name, Script->GetVariable(Name, Value));
        TestEqual(Name, Value, Expected);
    };
    Run(TEXT("x=400\nif x>300:\n    y=1\nelse:\n    y=1/0\nx=0\nif x:\n    y=missing\nelse:\n    y=y+1\nif -2:\n    z=3\nif -0:\n    z=99"));
    TestTrue(TEXT("Conditions complete"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Variable(TEXT("y"), 2); Variable(TEXT("z"), 3);
    TestEqual(TEXT("Only executed assignments counted"), Script->GetScriptResult().CompletedCommands, 5);
    Run(TEXT("if 1:\n    if 0:\n        x=1\n    else:\n        x=2\nelse:\n    x=3\ny=4"));
    Variable(TEXT("x"), 2); Variable(TEXT("y"), 4);
    Run(TEXT("if 0:\n    if missing:\n        x=1/0\n    move(1,2)\nelse:\n    x=5"));
    TestTrue(TEXT("Dead branch neither evaluates nor moves"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Variable(TEXT("x"), 5);
    Run(TEXT("x=1\nif missing:\n    x=2"));
    TestTrue(TEXT("Unknown condition errors"), Script->GetScriptResult().State == ETavernScriptState::Error);
    TestEqual(TEXT("Condition source line"), Script->GetScriptResult().Line, 2);
    Run(TEXT("if 1/(2-2):\n    x=2"));
    TestEqual(TEXT("Division condition source line"), Script->GetScriptResult().Line, 1);
    TestTrue(TEXT("Division condition diagnosis"), Script->GetScriptResult().Message.Contains(TEXT("Division by zero")));
    Run(TEXT("if 0:\n    x=2\nelse:\n    x=missing"));
    TestEqual(TEXT("Selected branch error line"), Script->GetScriptResult().Line, 4);
    TestFalse(TEXT("Syntax validated before movement"), Script->StartScript(TEXT("move(800,0)\nif 0:\n    x=("), Robot));
    TestEqual(TEXT("No commands before syntax failure"), Script->GetScriptResult().CompletedCommands, 0);
    TestTrue(TEXT("Budget program starts"), Script->StartScript(TEXT("if 0:\n    x=1\nelse:\n    x=2\ny=3"), Robot));
    Tick();
    double Value = 0;
    TestFalse(TEXT("Condition consumes entire tick budget"), Script->GetVariable(TEXT("x"), Value));
    Tick(); Variable(TEXT("x"), 2);
    TestFalse(TEXT("Assignment consumes entire tick budget"), Script->GetVariable(TEXT("y"), Value));
    Tick();
    TestTrue(TEXT("Complete after join"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    TestTrue(TEXT("True branch starts"), Script->StartScript(TEXT("if 1:\n    x=1\nelse:\n    x=2\ny=3"), Robot));
    Tick(); Tick(); Tick();
    TestFalse(TEXT("Skip-else jump also consumes tick budget"), Script->GetVariable(TEXT("y"), Value));
    Tick(); Variable(TEXT("y"), 3);
    TestTrue(TEXT("Stop between branch and body starts"), Script->StartScript(TEXT("if 1:\n    x=1"), Robot));
    Tick(); Script->StopScript(); Tick();
    TestFalse(TEXT("Stopped branch cannot execute"), Script->GetVariable(TEXT("x"), Value));
    Script->ResetScript();
    TestTrue(TEXT("Reset after branch"), Script->GetScriptResult().State == ETavernScriptState::Idle);
    Script->DestroyComponent();
    World->DestroyWorld(false);
    return true;
}
#endif
