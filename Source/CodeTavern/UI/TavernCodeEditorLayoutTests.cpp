#include "TavernCodeEditorWidget.h"
#include "../Script/TavernScriptTestRobot.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBoxSlot.h"
#include "Components/ScaleBox.h"
#include "Components/SizeBox.h"
#include "Components/ScrollBox.h"
#include "Fonts/CompositeFont.h"
#include "Layout/ArrangedChildren.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

namespace TavernLayoutTests
{
struct FFixture
{
    UWorld* World = nullptr;
    UTavernScriptComponent* Script = nullptr;
    TStrongObjectPtr<UTavernScriptTestRobot> Robot;
    TStrongObjectPtr<UTavernCodeEditorWidget> Widget;
    TSharedPtr<SWidget> Slate;
    explicit FFixture(UClass* Class = UTavernCodeEditorWidget::StaticClass())
    {
        World = UWorld::CreateWorld(EWorldType::Game, false);
        AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
        if (!Owner) return;
        Script = NewObject<UTavernScriptComponent>(Owner); Script->RegisterComponent();
        Robot.Reset(NewObject<UTavernScriptTestRobot>());
        Widget.Reset(CreateWidget<UTavernCodeEditorWidget>(World, Class));
        if (Widget.IsValid())
        {
            Widget->SetPreferencesPersistenceEnabled(false);
            Widget->ApplyWindowPreferences(FTavernEditorPreferences()); // Explicit baseline, independent of player settings.
            Widget->InitializeEditor(Script, Robot.Get());
            Slate = Widget->TakeWidget();
        }
    }
    ~FFixture()
    {
        if (Widget.IsValid()) Widget->ReleaseSlateResources(true);
        Slate.Reset(); Widget.Reset();
        if (Script) { Script->ResetScript(); Script->DestroyComponent(); }
        if (World) World->DestroyWorld(false);
    }
    bool Ready() const { return Script && Widget.IsValid() && Robot.IsValid() && Slate.IsValid(); }
    template<typename T> T* Find(const TCHAR* Name) const { return Cast<T>(Widget->GetWidgetFromName(FName(Name))); }
};

bool GeometryOf(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, const SWidget* Target, FGeometry& Out, int32 Depth = 0)
{
    if (Depth > 64) return false;
    if (&Widget.Get() == Target) { Out = Geometry; return true; }
    FArrangedChildren Children(EVisibility::Visible);
    Widget->ArrangeChildren(Geometry, Children);
    for (int32 I = 0; I < Children.Num(); ++I)
        if (GeometryOf(Children[I].Widget, Children[I].Geometry, Target, Out, Depth + 1)) return true;
    return false;
}

float Contrast(FLinearColor Text, FLinearColor Background)
{
    auto Luminance = [](FLinearColor C) { return .2126f * C.R + .7152f * C.G + .0722f * C.B; };
    const float A = Luminance(Text), B = Luminance(Background);
    return (FMath::Max(A, B) + .05f) / (FMath::Min(A, B) + .05f);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernEditorAssetAuditTest, "CodeTavern.UI.EditorAssetAudit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernEditorAssetAuditTest::RunTest(const FString& Parameters)
{
    UClass* WidgetClass = LoadClass<UTavernCodeEditorWidget>(nullptr, TEXT("/Game/UI/WBP_CodeEditor.WBP_CodeEditor_C"));
    if (!TestNotNull(TEXT("Existing Widget Blueprint loads"), WidgetClass)) return false;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("World"), World)) return false;
    TStrongObjectPtr<UTavernCodeEditorWidget> Widget(CreateWidget<UTavernCodeEditorWidget>(World, WidgetClass));
    if (!TestTrue(TEXT("Widget instance created"), Widget.IsValid())) { World->DestroyWorld(false); return false; }
    UTextBlock* Diagnostic = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("DiagnosticText")));
    TestNotNull(TEXT("Designer DiagnosticText exists"), Diagnostic);
    if (Diagnostic)
    {
        AddInfo(FString::Printf(TEXT("Designer DiagnosticText color=%s font=%g"),
            *Diagnostic->GetColorAndOpacity().GetSpecifiedColor().ToString(), Diagnostic->GetFont().Size));
        for (UWidget* Node = Diagnostic; Node; Node = Node->GetParent())
        {
            AddInfo(FString::Printf(TEXT("Designer path: %s class=%s visibility=%d opacity=%.2f"),
                *Node->GetName(), *Node->GetClass()->GetName(), int32(Node->GetVisibility()), Node->GetRenderOpacity()));
            if (UCanvasPanelSlot* Slot = Cast<UCanvasPanelSlot>(Node->Slot))
            {
                const FMargin Offsets = Slot->GetOffsets();
                const FAnchors Anchors = Slot->GetAnchors();
                AddInfo(FString::Printf(TEXT("Canvas offsets=(%.1f,%.1f,%.1f,%.1f), anchors=(%s,%s), auto=%d"),
                    Offsets.Left, Offsets.Top, Offsets.Right, Offsets.Bottom,
                    *Anchors.Minimum.ToString(), *Anchors.Maximum.ToString(), Slot->GetAutoSize()));
            }
            if (UVerticalBoxSlot* Slot = Cast<UVerticalBoxSlot>(Node->Slot))
                AddInfo(FString::Printf(TEXT("Vertical slot rule=%d value=%.2f"), int32(Slot->GetSize().SizeRule), Slot->GetSize().Value));
            if (UBorder* Border = Cast<UBorder>(Node))
                AddInfo(FString::Printf(TEXT("Border color=%s"), *Border->GetBrushColor().ToString()));
        }
    }
    AActor* Owner = World->SpawnActor<AActor>();
    UTavernScriptComponent* Script = NewObject<UTavernScriptComponent>(Owner);
    Script->RegisterComponent();
    TStrongObjectPtr<UTavernScriptTestRobot> Robot(NewObject<UTavernScriptTestRobot>());
    Widget->InitializeEditor(Script, Robot.Get());
    {
        TSharedRef<SWidget> Slate = Widget->TakeWidget();
        UMultiLineEditableTextBox* Input = Cast<UMultiLineEditableTextBox>(Widget->GetWidgetFromName(TEXT("CodeInput")));
        UButton* Run = Cast<UButton>(Widget->GetWidgetFromName(TEXT("RunButton")));
        UTextBlock* Display = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("DiagnosticText")));
        if (Input && Run && Display)
        {
            Input->SetText(FText::FromString(TEXT("move(200, 0)\nmove(1,)")));
            Run->OnClicked.Broadcast();
            AddInfo(FString::Printf(TEXT("Runtime diagnostic text='%s', interpreter line=%d, message='%s'"),
                *Display->GetText().ToString(), Script->GetScriptResult().Line, *Script->GetScriptResult().Message));
            TestTrue(TEXT("Real widget receives line diagnostic"), Display->GetText().ToString().Contains(TEXT("Line 2:")));
        }
        else AddError(TEXT("Required controls missing."));
        Widget->ReleaseSlateResources(true);
    }
    Script->ResetScript(); Script->DestroyComponent();
    Widget.Reset();
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernNativeLayoutTest, "CodeTavern.UI.EditorNativeLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernNativeLayoutTest::RunTest(const FString& Parameters)
{
    using namespace TavernLayoutTests;
    const FVector2D Sizes[] = {FVector2D(1280, 720), FVector2D(1920, 1080)};
    for (FVector2D Size : Sizes)
    {
        FFixture F;
        if (!TestTrue(TEXT("Native widget works without a Designer asset"), F.Ready())) return false;
        UBorder* Panel = F.Find<UBorder>(TEXT("EditorPanel"));
        UBorder* Console = F.Find<UBorder>(TEXT("ConsolePanel"));
        USizeBox* ConsoleSize = F.Find<USizeBox>(TEXT("ConsoleSize"));
        UMultiLineEditableTextBox* Input = F.Find<UMultiLineEditableTextBox>(TEXT("CodeInput"));
        UTextBlock* Diagnostic = F.Find<UTextBlock>(TEXT("DiagnosticText"));
        UButton* Run = F.Find<UButton>(TEXT("RunButton"));
        UButton* Stop = F.Find<UButton>(TEXT("StopButton"));
        if (!TestTrue(TEXT("Native controls/console created"), Panel && Console && ConsoleSize && Input && Diagnostic && Run && Stop)) return false;
        TestTrue(TEXT("Dark panel"), Panel->GetBrushColor().GetLuminance() < .05f);
        TestTrue(TEXT("Reserved console height"), ConsoleSize->GetHeightOverride() >= 140);
        TestEqual(TEXT("Readable program font"), Input->WidgetStyle.TextStyle.Font.Size, 16.f);
        const FCompositeFont* Font = Input->WidgetStyle.TextStyle.Font.GetCompositeFont();
        TestTrue(TEXT("Built-in monospaced font"), Font && !Font->DefaultTypeface.Fonts.IsEmpty()
            && Font->DefaultTypeface.Fonts[0].Font.GetFontFilename().Contains(TEXT("DroidSansMono")));
        TestTrue(TEXT("Program text contrast"), Contrast(Input->WidgetStyle.ForegroundColor.GetSpecifiedColor(), Console->GetBrushColor()) >= 4.5f);
        TestTrue(TEXT("Console text contrast"), Contrast(Diagnostic->GetColorAndOpacity().GetSpecifiedColor(), Console->GetBrushColor()) >= 4.5f);
        F.Slate->SlatePrepass(1.f);
        const FGeometry Root = FGeometry::MakeRoot(Size, FSlateLayoutTransform());
        FGeometry PanelGeometry, CodeGeometry, ConsoleGeometry, RunGeometry, StopGeometry;
        TestTrue(TEXT("Panel has arranged geometry"), GeometryOf(F.Slate.ToSharedRef(), Root, Panel->GetCachedWidget().Get(), PanelGeometry));
        TestTrue(TEXT("Code input has arranged geometry"), GeometryOf(F.Slate.ToSharedRef(), Root, Input->GetCachedWidget().Get(), CodeGeometry));
        TestTrue(TEXT("Console has arranged geometry"), GeometryOf(F.Slate.ToSharedRef(), Root, Console->GetCachedWidget().Get(), ConsoleGeometry));
        TestTrue(TEXT("Run has geometry"), GeometryOf(F.Slate.ToSharedRef(), Root, Run->GetCachedWidget().Get(), RunGeometry));
        TestTrue(TEXT("Stop has geometry"), GeometryOf(F.Slate.ToSharedRef(), Root, Stop->GetCachedWidget().Get(), StopGeometry));
        const FVector2D PanelEnd = PanelGeometry.LocalToAbsolute(PanelGeometry.GetLocalSize());
        const FVector2D ConsoleEnd = ConsoleGeometry.LocalToAbsolute(ConsoleGeometry.GetLocalSize());
        TestTrue(TEXT("Panel remains on left; world visible on right"), PanelEnd.X < Size.X * .45);
        TestTrue(TEXT("Panel fits viewport height"), PanelEnd.Y <= Size.Y);
        TestTrue(TEXT("Console stays inside panel"), ConsoleEnd.Y <= PanelEnd.Y && ConsoleEnd.X <= PanelEnd.X);
        TestTrue(TEXT("Large code editing area"), CodeGeometry.GetLocalSize().Y > 250);
        TestTrue(TEXT("Buttons share a row"), FMath::IsNearlyEqual(RunGeometry.GetAbsolutePosition().Y, StopGeometry.GetAbsolutePosition().Y, 1.));
        TestTrue(TEXT("Stop follows Run"), StopGeometry.GetAbsolutePosition().X > RunGeometry.GetAbsolutePosition().X);
        AddInfo(FString::Printf(TEXT("%gx%g: panel end %s, console end %s, code height %.1f"), Size.X, Size.Y,
            *PanelEnd.ToString(), *ConsoleEnd.ToString(), CodeGeometry.GetLocalSize().Y));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWidgetDiagnosticsTest, "CodeTavern.UI.EditorWidgetDiagnostics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWidgetDiagnosticsTest::RunTest(const FString& Parameters)
{
    using namespace TavernLayoutTests;
    UClass* Class = LoadClass<UTavernCodeEditorWidget>(nullptr, TEXT("/Game/UI/WBP_CodeEditor.WBP_CodeEditor_C"));
    if (!TestNotNull(TEXT("Existing WBP retained"), Class)) return false;
    FFixture F(Class);
    if (!TestTrue(TEXT("Widget fixture"), F.Ready())) return false;
    UMultiLineEditableTextBox* Input = F.Find<UMultiLineEditableTextBox>(TEXT("CodeInput"));
    UButton* Run = F.Find<UButton>(TEXT("RunButton"));
    UTextBlock* Diagnostic = F.Find<UTextBlock>(TEXT("DiagnosticText"));
    UBorder* Console = F.Find<UBorder>(TEXT("ConsolePanel"));
    if (!TestTrue(TEXT("Native console in existing WBP"), Input && Run && Diagnostic && Console)) return false;
    const FString Source = TEXT("move(200, 0)\nmove(1,)");
    Input->SetText(FText::FromString(Source));
    Run->OnClicked.Broadcast();
    TestTrue(TEXT("Interpreter reports Error"), F.Script->GetScriptResult().State == ETavernScriptState::Error);
    TestEqual(TEXT("Interpreter source line"), F.Script->GetScriptResult().Line, 2);
    const FString Displayed = Diagnostic->GetText().ToString();
    TestTrue(TEXT("Session-formatted error reaches visible console"), Displayed.Contains(TEXT("[Error] Line 2: Expected numeric expression.")));
    TestEqual(TEXT("No movement before syntax failure"), F.Robot->Targets.Num(), 0);
    TestTrue(TEXT("Diagnostic visibility"), Diagnostic->GetVisibility() == ESlateVisibility::Visible);
    TestTrue(TEXT("Diagnostic opacity"), Diagnostic->GetRenderOpacity() > .99f);
    TestTrue(TEXT("Error contrast"), Contrast(Diagnostic->GetColorAndOpacity().GetSpecifiedColor(), Console->GetBrushColor()) >= 4.5f);
    F.Widget->RefreshEditorView(); F.Widget->RefreshEditorView();
    TestEqual(TEXT("Polling does not duplicate console entries"), Diagnostic->GetText().ToString(), Displayed);
    F.Widget->ClearConsole(); F.Widget->RefreshEditorView();
    TestTrue(TEXT("Clear console does not repopulate on timer"), Diagnostic->GetText().IsEmpty());
    TestTrue(TEXT("Clear does not reset interpreter"), F.Script->GetScriptResult().State == ETavernScriptState::Error);
    for (int32 I = 0; I < 160; ++I) Run->OnClicked.Broadcast();
    TArray<FString> Lines;
    Diagnostic->GetText().ToString().ParseIntoArrayLines(Lines, true);
    TestTrue(TEXT("Console entry count bounded"), Lines.Num() <= 128);
    TestTrue(TEXT("Console character count bounded"), Diagnostic->GetText().ToString().Len() <= 32768);
    TestEqual(TEXT("Source preserved"), Input->GetText().ToString(), Source);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWidgetControlsTest, "CodeTavern.UI.EditorWidgetControls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTavernWidgetControlsTest::RunTest(const FString& Parameters)
{
    using namespace TavernLayoutTests;
    FFixture F;
    if (!TestTrue(TEXT("Fixture"), F.Ready())) return false;
    UMultiLineEditableTextBox* Input = F.Find<UMultiLineEditableTextBox>(TEXT("CodeInput"));
    UButton* Run = F.Find<UButton>(TEXT("RunButton"));
    UButton* Stop = F.Find<UButton>(TEXT("StopButton"));
    const FString Source = TEXT("move(200,0)\nmove(400,0)");
    Input->SetText(FText::FromString(Source));
    F.Widget->ReleaseSlateResources(true); F.Slate.Reset(); F.Slate = F.Widget->TakeWidget();
    TestEqual(TEXT("Rebuild preserves typed source"), Input->GetText().ToString(), Source);
    Run->OnClicked.Broadcast();
    TestTrue(TEXT("Running disables Run and locks code"), !Run->GetIsEnabled() && Input->GetIsReadOnly());
    TestTrue(TEXT("Stop enabled while running"), Stop->GetIsEnabled());
    F.Script->TickComponent(.016f, LEVELTICK_All, nullptr);
    F.Widget->RefreshEditorView();
    TestTrue(TEXT("Actual command pending"), F.Robot->bPending);
    TestEqual(TEXT("One asynchronous move"), F.Robot->Targets.Num(), 1);
    F.Robot->Finish(ERobotMoveOutcome::Reached);
    F.Script->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Second move only after success"), F.Robot->Targets.Num(), 2);
    Stop->OnClicked.Broadcast();
    TestTrue(TEXT("Actual Stop handler cancels movement"), !F.Robot->bPending && F.Script->GetScriptResult().State == ETavernScriptState::Stopped);
    TestTrue(TEXT("Editing restored"), Run->GetIsEnabled() && !Input->GetIsReadOnly() && !Stop->GetIsEnabled());
    F.Robot->GetMoveFinishedDelegate().Broadcast(ERobotMoveOutcome::Reached);
    F.Script->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Late completion cannot run more commands"), F.Robot->Targets.Num(), 2);
    return true;
}
#endif
