#include "TavernScriptParser.h"
#include "TavernScriptComponent.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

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
        TestEqual(TEXT("Second y"), Code[1].Y, 500.0);
        TestEqual(TEXT("Third line"), Code[2].Line, 3);
    }
    TestTrue(TEXT("Whitespace, signs, fractions, mixed newlines"),
        FTavernScriptParser::Parse(TEXT("\r\n\tmove(-.5, +12.)\rmove(0.25, -3)\n"), Code, Error));
    if (Code.Num() == 2)
    {
        TestEqual(TEXT("Signed fraction"), Code[0].X, -0.5);
        TestEqual(TEXT("CR line number"), Code[1].Line, 3);
    }
    TestTrue(TEXT("Empty source"), FTavernScriptParser::Parse(TEXT(" \t\r\n\n"), Code, Error));
    TestEqual(TEXT("Empty instructions"), Code.Num(), 0);
    const TCHAR* Invalid[] = {
        TEXT("move(1)"), TEXT("move(1 2)"), TEXT("move(1,2,3)"), TEXT("move(1,2"),
        TEXT("move(1,2);"), TEXT("move(1,2) move(3,4)"), TEXT("Move(1,2)"),
        TEXT("move(nan,0)"), TEXT("move(inf,0)"), TEXT("move(1e3,0)"), TEXT("move(+,0)"),
        TEXT("move(.,0)"), TEXT("move(--1,0)"), TEXT("move(1,\n2)"), TEXT("while True:"),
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
