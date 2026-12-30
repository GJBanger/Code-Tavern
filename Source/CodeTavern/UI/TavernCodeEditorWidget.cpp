#include "TavernCodeEditorWidget.h"
#include "Components/Button.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "TimerManager.h"

void UTavernCodeEditorWidget::EnsureSession()
{
    if (!Session) Session = NewObject<UTavernCodeEditorSession>(this);
}

bool UTavernCodeEditorWidget::InitializeEditor(UTavernScriptComponent* Component, UObject* RobotTarget)
{
    EnsureSession();
    const bool bConnected = Session->BindInterpreter(Component, RobotTarget);
    if (bConnected) { ConsoleLines.Reset(); bHasConsoleSnapshot = false; }
    RefreshEditorView();
    return bConnected;
}

TSharedRef<SWidget> UTavernCodeEditorWidget::RebuildWidget()
{
    if (!WidgetTree) Initialize();
    if (bUseNativeLayout && !IsDesignTime()) BuildNativeLayout();
    return Super::RebuildWidget();
}

void UTavernCodeEditorWidget::NativeConstruct()
{
    Super::NativeConstruct();
    EnsureSession();
    if (RunButton) RunButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleRunClicked);
    if (StopButton) StopButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleStopClicked);
    if (ClearButton) ClearButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::ClearConsole);
    if (UWorld* World = GetWorld())
        World->GetTimerManager().SetTimer(RefreshTimer, this, &UTavernCodeEditorWidget::RefreshEditorView, .1f, true);
    if (!CodeInput || !RunButton || !StopButton || !StateText || !DiagnosticText)
        UE_LOG(LogTemp, Warning, TEXT("Code editor: create all required BindWidget controls; see STAGE_3_2_EDITOR.md."));
    RefreshEditorView();
}

void UTavernCodeEditorWidget::NativeDestruct()
{
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(RefreshTimer);
    if (RunButton) RunButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleRunClicked);
    if (StopButton) StopButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleStopClicked);
    if (ClearButton) ClearButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::ClearConsole);
    // Removing a view is not an implicit command to stop another caller's program.
    Super::NativeDestruct();
}

void UTavernCodeEditorWidget::HandleRunClicked()
{
    EnsureSession();
    bHasConsoleSnapshot = false;
    if (CodeInput) Session->RunSource(CodeInput->GetText().ToString());
    RefreshEditorView();
}

void UTavernCodeEditorWidget::HandleStopClicked()
{
    EnsureSession();
    Session->Stop();
    RefreshEditorView();
}

void UTavernCodeEditorWidget::RefreshEditorView()
{
    EnsureSession();
    const FTavernCodeEditorView View = Session->GetView();
    if (StateText) StateText->SetText(View.StateText);
    if (NativeRoot && bUseNativeLayout) UpdateConsole(View);
    else if (DiagnosticText) DiagnosticText->SetText(View.DiagnosticText);
    const FLinearColor StatusColor = View.Result.State == ETavernScriptState::Error
        ? FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FFB4A9")))
        : View.Result.State == ETavernScriptState::Running ? FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("F4C36B")))
        : View.Result.State == ETavernScriptState::Completed ? FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("75D7B0")))
        : FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("AAB9CC")));
    if (StateText) StateText->SetColorAndOpacity(StatusColor);
    const bool bLayoutValid = CodeInput && RunButton && StopButton && StateText && DiagnosticText;
    if (RunButton) RunButton->SetIsEnabled(bLayoutValid && View.bCanRun);
    if (StopButton) StopButton->SetIsEnabled(View.bCanStop);
    if (CodeInput) CodeInput->SetIsReadOnly(View.Result.State == ETavernScriptState::Running);
}

void UTavernCodeEditorWidget::ClearConsole()
{
    ConsoleLines.Reset();
    bHasConsoleSnapshot = true;
    EnsureSession();
    const FTavernCodeEditorView View = Session->GetView();
    LastConsoleState = View.Result.State;
    LastDiagnostic = View.DiagnosticText.ToString();
    if (DiagnosticText) DiagnosticText->SetText(FText::GetEmpty());
}

void UTavernCodeEditorWidget::UpdateConsole(const FTavernCodeEditorView& View)
{
    if (!DiagnosticText || (bHasConsoleSnapshot && LastConsoleState == View.Result.State
        && LastDiagnostic == View.DiagnosticText.ToString())) return;
    bHasConsoleSnapshot = true;
    LastConsoleState = View.Result.State;
    LastDiagnostic = View.DiagnosticText.ToString();
    FString Message = LastDiagnostic;
    if (Message.IsEmpty())
    {
        switch (View.Result.State)
        {
        case ETavernScriptState::Running: Message = TEXT("Program started."); break;
        case ETavernScriptState::Completed: Message = FString::Printf(TEXT("Finished %d commands."), View.Result.CompletedCommands); break;
        case ETavernScriptState::Stopped: Message = TEXT("Execution stopped."); break;
        default: Message = TEXT("Ready. Run a program to see diagnostics."); break;
        }
    }
    // The session is the sole owner of error/line formatting. The view only records its text.
    FString Entry = FString::Printf(TEXT("[%s] %s"), *View.StateText.ToString(), *Message);
    if (Entry.Len() > 4096) Entry = Entry.Left(4093) + TEXT("...");
    ConsoleLines.Add(MoveTemp(Entry));
    int32 Characters = 0;
    for (const FString& Line : ConsoleLines) Characters += Line.Len() + 2;
    for (; ConsoleLines.Num() > 128 || Characters > 32768;)
    {
        Characters -= ConsoleLines[0].Len() + 2;
        ConsoleLines.RemoveAt(0);
    }
    DiagnosticText->SetVisibility(ESlateVisibility::Visible);
    DiagnosticText->SetRenderOpacity(1);
    DiagnosticText->SetColorAndOpacity(View.Result.State == ETavernScriptState::Error
        ? FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("FFB4A9")))
        : FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("B8C7DA"))));
    DiagnosticText->SetText(FText::FromString(FString::Join(ConsoleLines, TEXT("\n\n"))));
    if (ConsoleScroll) ConsoleScroll->ScrollToEnd();
}
