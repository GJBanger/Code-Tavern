#include "TavernCodeEditorWidget.h"
#include "TavernCodeInput.h"
#include "Components/Button.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/Border.h"
#include "Components/EditableTextBox.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"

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
    if (!bDraftInitialized)
    {
        Session->UpdateDraft(FString(), CodeInput ? CodeInput->GetText().ToString() : FString());
        bDraftInitialized = true;
    }
    else SyncDraft(); // Programmatic UMG SetText does not broadcast OnTextChanged; retain it across Slate rebuilds.
    Session->InitializeProgramLibrary();
    if (CodeInput) CodeInput->OnTextChanged.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleDraftChanged);
    if (ProgramNameInput) ProgramNameInput->OnTextChanged.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleNameChanged);
    if (ProgramList) ProgramList->OnSelectionChanged.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleSelection);
    if (SaveButton) SaveButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleSave);
    if (LoadButton) LoadButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleLoad);
    if (NewButton) NewButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleNew);
    if (ConfirmButton) ConfirmButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleConfirm);
    if (CancelButton) CancelButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleCancel);
    if (RunButton) RunButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleRunClicked);
    if (StopButton) StopButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::HandleStopClicked);
    if (ClearButton) ClearButton->OnClicked.AddUniqueDynamic(this, &UTavernCodeEditorWidget::ClearConsole);
    if (UWorld* World = GetWorld())
        World->GetTimerManager().SetTimer(RefreshTimer, this, &UTavernCodeEditorWidget::RefreshEditorView, .1f, true);
    if (!CodeInput || !RunButton || !StopButton || !StateText || !DiagnosticText)
        UE_LOG(LogTemp, Warning, TEXT("Code editor: required controls are missing. Check the native layout or Widget Blueprint bindings for CodeInput, RunButton, StopButton, StateText and DiagnosticText."));
    RefreshEditorView();
    if (!PreferencesLoadError.IsEmpty()) { AppendConsole(TEXT("[Settings / Error] ") + PreferencesLoadError); PreferencesLoadError.Reset(); }
}

void UTavernCodeEditorWidget::NativeDestruct()
{
    FinishWindowAction(); SavePreferences();
    if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(RefreshTimer);
    if (RunButton) RunButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleRunClicked);
    if (StopButton) StopButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleStopClicked);
    if (ClearButton) ClearButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::ClearConsole);
    if (CodeInput) CodeInput->OnTextChanged.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleDraftChanged);
    if (ProgramNameInput) ProgramNameInput->OnTextChanged.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleNameChanged);
    if (ProgramList) ProgramList->OnSelectionChanged.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleSelection);
    if (SaveButton) SaveButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleSave);
    if (LoadButton) LoadButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleLoad);
    if (NewButton) NewButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleNew);
    if (ConfirmButton) ConfirmButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleConfirm);
    if (CancelButton) CancelButton->OnClicked.RemoveDynamic(this, &UTavernCodeEditorWidget::HandleCancel);
    // Removing a view is not an implicit command to stop another caller's program.
    Super::NativeDestruct();
}

void UTavernCodeEditorWidget::HandleRunClicked()
{
    EnsureSession();
    bHasConsoleSnapshot = false;
    SyncDraft();
    if (CodeInput)
    {
        DiagnosticSource = CodeInput->GetText().ToString();
        DiagnosticLine = 0;
        Session->RunSource(DiagnosticSource);
    }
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
    const auto Palette = FTavernEditorPalette::Get(Preferences.bLight);
    const FLinearColor StatusColor = View.Result.State == ETavernScriptState::Error ? Palette.Error
        : View.Result.State == ETavernScriptState::Running ? Palette.Warning
        : View.Result.State == ETavernScriptState::Completed ? Palette.Success : Palette.Muted;
    if (StateText) StateText->SetColorAndOpacity(StatusColor);
    const bool bLayoutValid = CodeInput && RunButton && StopButton && StateText && DiagnosticText;
    if (RunButton) RunButton->SetIsEnabled(bLayoutValid && View.bCanRun);
    if (StopButton) StopButton->SetIsEnabled(View.bCanStop);
    RefreshPrograms();
    ArrangeWindow();
    if (auto* Input = Cast<UTavernCodeInput>(CodeInput))
    {
        DiagnosticLine = View.Result.State == ETavernScriptState::Error ? View.Result.Line : 0;
        Input->SetErrorLine(Input->GetText().ToString().Equals(DiagnosticSource, ESearchCase::CaseSensitive) ? DiagnosticLine : 0);
    }
}

void UTavernCodeEditorWidget::ClearConsole()
{
    ConsoleLines.Reset();
    bHasConsoleSnapshot = true;
    EnsureSession();
    const FTavernCodeEditorView View = Session->GetView();
    LastConsoleState = View.Result.State;
    LastDiagnostic = View.DiagnosticText.ToString();
    LastProgramMessage = Session->GetProgramMessageSerial();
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
    AppendConsole(MoveTemp(Entry));
}

void UTavernCodeEditorWidget::AppendConsole(FString Entry)
{
    if (!DiagnosticText) return;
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
    const auto Palette = FTavernEditorPalette::Get(Preferences.bLight);
    DiagnosticText->SetColorAndOpacity(Session->GetView().Result.State == ETavernScriptState::Error ? Palette.Error : Palette.Muted);
    DiagnosticText->SetText(FText::FromString(FString::Join(ConsoleLines, TEXT("\n\n"))));
    if (ConsoleScroll) ConsoleScroll->ScrollToEnd();
}

void UTavernCodeEditorWidget::SyncDraft()
{
    if (bUpdatingDraft) return;
    Session->UpdateDraft(ProgramNameInput ? ProgramNameInput->GetText().ToString() : Session->GetDraftName(),
        CodeInput ? CodeInput->GetText().ToString() : Session->GetDraftSource());
}

void UTavernCodeEditorWidget::HandleDraftChanged(const FText& Text)
{
    if (bUpdatingDraft) return;
    // Consume the event value directly; preserve all source characters.
    Session->UpdateDraft(Session->GetDraftName(), Text.ToString());
    RefreshEditorView();
}
void UTavernCodeEditorWidget::HandleNameChanged(const FText& Text)
{
    if (bUpdatingDraft) return;
    Session->UpdateDraft(Text.ToString(), Session->GetDraftSource());
    RefreshEditorView();
}
void UTavernCodeEditorWidget::HandleSave() { SyncDraft(); Session->RequestSave(); RefreshEditorView(); }
void UTavernCodeEditorWidget::HandleLoad()
{
    SyncDraft();
    if (ProgramList && !ProgramList->GetSelectedOption().IsEmpty()) Session->RequestLoad(ProgramList->GetSelectedOption());
    else Session->ReloadPrograms();
    RefreshEditorView();
}
void UTavernCodeEditorWidget::HandleNew() { SyncDraft(); Session->RequestNew(); RefreshEditorView(); }
void UTavernCodeEditorWidget::HandleConfirm() { Session->ConfirmProgramAction(); RefreshEditorView(); }
void UTavernCodeEditorWidget::HandleCancel() { Session->CancelProgramAction(); RefreshEditorView(); }
void UTavernCodeEditorWidget::HandleSelection(FString Name, ESelectInfo::Type SelectionType)
{
    if (bUpdatingDraft || Name.IsEmpty()) return;
    SyncDraft(); Session->RequestLoad(Name); RefreshEditorView();
}

void UTavernCodeEditorWidget::RefreshPrograms()
{
    if (!bDraftInitialized) return; // InitializeEditor may precede TakeWidget/NativeConstruct.
    const FTavernProgramEditorView View = Session->GetProgramView();
    TGuardValue<bool> Guard(bUpdatingDraft, true);
    if (CodeInput)
    {
        if (!CodeInput->GetText().ToString().Equals(Session->GetDraftSource(), ESearchCase::CaseSensitive))
            CodeInput->SetText(FText::FromString(Session->GetDraftSource()));
        CodeInput->SetIsReadOnly(View.bSourceLocked);
    }
    if (ProgramNameInput)
    {
        if (!ProgramNameInput->GetText().ToString().Equals(Session->GetDraftName(), ESearchCase::CaseSensitive))
            ProgramNameInput->SetText(FText::FromString(Session->GetDraftName()));
        ProgramNameInput->SetIsReadOnly(View.bSourceLocked);
    }
    if (ProgramList)
    {
        if (DisplayedPrograms != View.Names)
        {
            DisplayedPrograms = View.Names; ProgramList->ClearOptions();
            for (const FString& Name : DisplayedPrograms) ProgramList->AddOption(Name);
        }
        if (!View.LoadedName.IsEmpty()) ProgramList->SetSelectedOption(View.LoadedName);
        else ProgramList->ClearSelection();
        ProgramList->SetIsEnabled(!View.bSourceLocked);
    }
    if (SaveButton) SaveButton->SetIsEnabled(View.bCanSave);
    if (LoadButton) LoadButton->SetIsEnabled(View.bCanLoad);
    if (NewButton) NewButton->SetIsEnabled(View.bCanNew);
    if (ConfirmationPanel) ConfirmationPanel->SetVisibility(View.bPending ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (ConfirmationText) ConfirmationText->SetText(View.Confirmation);
    if (ProgramLabel) ProgramLabel->SetText(FText::FromString(View.bDirty ? TEXT("PROGRAM  /  unsaved changes") : TEXT("PROGRAM  /  saved or empty")));
    if (LastProgramMessage != Session->GetProgramMessageSerial())
    {
        LastProgramMessage = Session->GetProgramMessageSerial();
        AppendConsole(FString::Printf(TEXT("[Programs%s] %s"), Session->IsProgramMessageError() ? TEXT(" / Error") : TEXT(""), *Session->GetProgramMessage()));
    }
}

UWidget* UTavernCodeEditorWidget::MakeProgramOption(FString Name)
{
    UTextBlock* Label = WidgetTree->ConstructWidget<UTextBlock>();
    Label->SetText(FText::FromString(Name));
    Label->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12));
    Label->SetColorAndOpacity(FTavernEditorPalette::Get(Preferences.bLight).Text);
    GeneratedOptionLabels.RemoveAll([](const auto& Item) { return !Item.IsValid(); });
    GeneratedOptionLabels.Add(Label);
    return Label;
}

ESlateVisibility UTavernCodeEditorWidget::GetProgramNameHintVisibility() const
{
    return ProgramNameInput && ProgramNameInput->GetText().IsEmpty()
        ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
}
