#include "TavernCodeInput.h"
#include "TavernCodeSlate.h"
#include "TavernCodeEditorWidget.h"
#include "../Script/TavernScriptTestRobot.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Components/Button.h"
#include "Input/Events.h"
#include "Kismet/GameplayStatics.h"

namespace TavernCodeInputTests
{
struct FInputFixture
{
    TStrongObjectPtr<UTavernCodeInput> Input{NewObject<UTavernCodeInput>()};
    TSharedPtr<SWidget> Slate;
    FInputFixture()
    {
        Input->SetAutoWrapText(false); Input->SetMargin(FMargin(64, 0, 0, 0));
        Slate = Input->TakeWidget();
    }
    ~FInputFixture() { Input->ReleaseSlateResources(true); Slate.Reset(); }
    void Text(const FString& Text) { Input->SetText(FText::FromString(Text)); Input->GetCodeBox()->GoTo(ETextLocation::EndOfDocument); }
    FReply Char(TCHAR C) { return Input->HandleCodeCharacter(FGeometry(), FCharacterEvent(C, FModifierKeysState(), 0u, false)); }
    FReply Enter()
    {
        FReply Result = Input->GetCodeBox()->SendKey(FKeyEvent(EKeys::Enter, FModifierKeysState(), 0u, false, 0, 0));
        Input->GetCodeBox()->SendCharacter(FCharacterEvent('\r', FModifierKeysState(), 0u, false));
        return Result;
    }
};
class FMemoryStorage : public ITavernProgramStorage
{
public:
    TArray<uint8> Bytes;
    ETavernProgramRead Read(USaveGame*& Out, FString&) override
    { Out = Bytes.IsEmpty() ? nullptr : UGameplayStatics::LoadGameFromMemory(Bytes); return Bytes.IsEmpty() ? ETavernProgramRead::Missing : ETavernProgramRead::Loaded; }
    bool Write(UTavernProgramSaveGame* Data, FString&) override { return UGameplayStatics::SaveGameToMemory(Data, Bytes); }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernCodeLinesTest, "CodeTavern.UI.CodeInput.LinesAndScroll",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernCodeLinesTest::RunTest(const FString&)
{
    using namespace TavernCodeInputTests;
    FInputFixture F;
    for (const auto& Case : TArray<TPair<FString,int32>>{{TEXT(""),1},{TEXT("x=1"),1},{TEXT("a\nb\n"),3},{TEXT("a\r\nb\r\n"),3},{TEXT("a\nb\nc"),3}})
    {
        F.Text(Case.Key);
        TestEqual(TEXT("Source line count includes trailing empty line"), F.Input->GetSourceLineCount(), Case.Value);
        TestTrue(TEXT("Counting does not normalize source"), F.Input->GetText().ToString().Equals(Case.Key, ESearchCase::CaseSensitive));
    }
    F.Text(TEXT("a\nb\nc\nd\ne"));
    auto Layout = F.Input->GetCodeLayout();
    if (!TestTrue(TEXT("Actual text layout available"), Layout.IsValid())) return false;
    Layout->UpdateIfNeeded();
    TestEqual(TEXT("No wrap: one view per source line"), Layout->GetLineViews().Num(), 5);
    const double OriginalY = Layout->GetLineViews()[2].Offset.Y;
    Layout->SetVisibleRegion(FVector2D(400, 80), FVector2D(0, 17));
    TestEqual(TEXT("Line coordinates reflect exact vertical pixel scroll"), Layout->GetLineViews()[2].Offset.Y, OriginalY - 17);
    const double ScrolledY = Layout->GetLineViews()[2].Offset.Y;
    Layout->SetVisibleRegion(FVector2D(400, 80), FVector2D(90, 17));
    TestEqual(TEXT("Horizontal scrolling does not affect gutter Y"), Layout->GetLineViews()[2].Offset.Y, ScrolledY);
    F.Input->SetErrorLine(3);
    TestEqual(TEXT("Diagnostic uses source model line"), F.Input->GetErrorLine(), 3);
    TestEqual(TEXT("Source model index matches gutter and error"), Layout->GetLineViews()[2].ModelIndex, 2);
    TestTrue(TEXT("Decorations leave source exact"), F.Input->GetText().ToString().Equals(TEXT("a\nb\nc\nd\ne"), ESearchCase::CaseSensitive));
    F.Text(TEXT("single")); F.Input->SetErrorLine(3);
    TestEqual(TEXT("Out of range diagnostic hidden"), F.Input->GetErrorLine(), 0);
    TestEqual(TEXT("Deletion updates line count"), F.Input->GetSourceLineCount(), 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernCodeIndentTest, "CodeTavern.UI.CodeInput.Indentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernCodeIndentTest::RunTest(const FString&)
{
    using namespace TavernCodeInputTests;
    FInputFixture F;
    TestEqual(TEXT("Ordinary Enter retains indentation"), UTavernCodeInput::NewLineIndent(TEXT("    x=1")), FString(TEXT("    ")));
    for (const TCHAR* Header : {TEXT("if x:"),TEXT("while x:"),TEXT("def f():"),TEXT("else:  ")})
        TestEqual(TEXT("Colon adds four"), UTavernCodeInput::NewLineIndent(Header), FString(TEXT("    ")));
    F.Text(TEXT("    if x:")); TestTrue(TEXT("Real Enter key-down plus char handled once"), F.Enter().IsEventHandled());
    TestTrue(TEXT("Actual Slate insertion has nested indentation"), F.Input->GetText().ToString().EndsWith(TEXT("\n        ")));
    F.Char('\b'); TestTrue(TEXT("Backspace removes one indentation stop"), F.Input->GetText().ToString().EndsWith(TEXT("\n    ")));
    F.Text(TEXT("      ")); F.Char('\b'); TestEqual(TEXT("Partial stop snaps to previous four"), F.Input->GetText().ToString(), FString(TEXT("    ")));
    F.Text(TEXT("    x")); TestFalse(TEXT("Content backspace remains standard Slate"), F.Char('\b').IsEventHandled());
    F.Text(TEXT("x"));
    const FKeyEvent Tab(EKeys::Tab, FModifierKeysState(), 0u, false, 0, 0);
    TestTrue(TEXT("Tab key handled through Slate"), F.Input->GetCodeBox()->SendKey(Tab).IsEventHandled());
    TestEqual(TEXT("Tab inserts exactly four spaces"), F.Input->GetText().ToString(), FString(TEXT("x    ")));
    F.Char('\t'); TestEqual(TEXT("Tab char does not duplicate insertion"), F.Input->GetText().ToString(), FString(TEXT("x    ")));
    F.Text(TEXT("if x:\n    move(1,0)"));
    F.Input->GetCodeBox()->SelectRange(FTextLocation(0,0), FTextLocation(1,4));
    F.Enter();
    TestEqual(TEXT("Enter replaces selection at its beginning using native Slate line endings"),
        F.Input->GetText().ToString(), FString(LINE_TERMINATOR) + TEXT("move(1,0)"));
    F.Text(TEXT("if 1:")); F.Input->SetIsReadOnly(true);
    TestFalse(TEXT("Read-only Enter not intercepted"), F.Char('\r').IsEventHandled());
    TestFalse(TEXT("Read-only Tab not intercepted"), F.Input->HandleCodeKey(FGeometry(), Tab).IsEventHandled());
    TestEqual(TEXT("Running lock leaves source exact"), F.Input->GetText().ToString(), FString(TEXT("if 1:")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernCodeIntegrationTest, "CodeTavern.UI.CodeInput.DiagnosticsAndSaveLoad",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernCodeIntegrationTest::RunTest(const FString&)
{
    using namespace TavernCodeInputTests;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
    if (!TestNotNull(TEXT("World owner"), Owner)) return false;
    auto Script = NewObject<UTavernScriptComponent>(Owner); Script->RegisterComponent();
    TStrongObjectPtr<UTavernScriptTestRobot> Robot(NewObject<UTavernScriptTestRobot>());
    TStrongObjectPtr<UTavernCodeEditorWidget> Widget(CreateWidget<UTavernCodeEditorWidget>(World));
    Widget->InitializeEditor(Script, Robot.Get()); TSharedPtr<SWidget> Slate = Widget->TakeWidget();
    auto Input = Cast<UTavernCodeInput>(Widget->GetWidgetFromName(TEXT("CodeInput")));
    if (TestNotNull(TEXT("Existing widget uses specialized UMG field"), Input))
    {
        Input->SetText(FText::FromString(TEXT("move(200,0)\nmove(1,)")));
        CastChecked<UButton>(Widget->GetWidgetFromName(TEXT("RunButton")))->OnClicked.Broadcast();
        TestEqual(TEXT("Parser diagnostic highlights original line"), Input->GetErrorLine(), 2);
        TestEqual(TEXT("Bad syntax never moves"), Robot->Targets.Num(), 0);
        auto Library = NewObject<UTavernProgramLibrary>(Widget.Get()); Library->SetStorage(MakeShared<FMemoryStorage>());
        auto Session = Widget->GetEditorSession(); Session->UseProgramLibrary(Library);
        const FString Exact = TEXT("def f():\r\n    move(1,0)  \r\n\r\nf()\n");
        Session->UpdateDraft(TEXT("Exact"), Exact); Session->RequestSave(); Session->RequestNew(); Session->RequestLoad(TEXT("Exact"));
        Widget->RefreshEditorView();
        TestTrue(TEXT("Save/load into specialized control preserves exact source"), Input->GetText().ToString().Equals(Exact, ESearchCase::CaseSensitive));
        TestEqual(TEXT("Loaded line count refreshed"), Input->GetSourceLineCount(), 5);
        TestEqual(TEXT("Old diagnostic not applied to different document"), Input->GetErrorLine(), 0);
        Session->UpdateDraft(TEXT("Exact"), TEXT("x=1/0")); Widget->RefreshEditorView();
        CastChecked<UButton>(Widget->GetWidgetFromName(TEXT("RunButton")))->OnClicked.Broadcast();
        Script->TickComponent(.016f, LEVELTICK_All, nullptr); Widget->RefreshEditorView();
        TestEqual(TEXT("Runtime error highlights source line"), Input->GetErrorLine(), 1);
        Session->UpdateDraft(TEXT("Exact"), TEXT("move(200,0)")); Widget->RefreshEditorView();
        CastChecked<UButton>(Widget->GetWidgetFromName(TEXT("RunButton")))->OnClicked.Broadcast();
        TestTrue(TEXT("Running locks specialized field"), Input->GetIsReadOnly());
        TestEqual(TEXT("New Run clears prior highlight"), Input->GetErrorLine(), 0);
        CastChecked<UButton>(Widget->GetWidgetFromName(TEXT("StopButton")))->OnClicked.Broadcast();
        TestFalse(TEXT("Stop restores editing"), Input->GetIsReadOnly());
    }
    Widget->ReleaseSlateResources(true); Slate.Reset(); Widget.Reset(); Script->DestroyComponent(); World->DestroyWorld(false);
    return true;
}
#endif
