#include "TavernCodeEditorSession.h"
#include "../World/RobotControl.h"
#include "GameFramework/Actor.h"

namespace
{
FText StateLabel(ETavernScriptState State)
{
    switch (State)
    {
    case ETavernScriptState::Idle: return FText::FromString(TEXT("Idle"));
    case ETavernScriptState::Running: return FText::FromString(TEXT("Running"));
    case ETavernScriptState::Stopped: return FText::FromString(TEXT("Stopped"));
    case ETavernScriptState::Completed: return FText::FromString(TEXT("Completed"));
    default: return FText::FromString(TEXT("Error"));
    }
}

FText Diagnostic(const FTavernScriptResult& Result)
{
    if (Result.Line <= 0) return FText::FromString(Result.Message);
    return FText::Format(NSLOCTEXT("TavernCodeEditor", "LineDiagnostic", "Line {0}: {1}"),
        FText::AsNumber(Result.Line), FText::FromString(Result.Message));
}
}

UObject* UTavernCodeEditorSession::ResolveTarget() const
{
    UTavernScriptComponent* Script = Interpreter.Get();
    return bExplicitTarget ? Target.Get() : Script ? Script->GetOwner() : nullptr;
}

FString UTavernCodeEditorSession::ConnectionError() const
{
    const UTavernScriptComponent* Script = Interpreter.Get();
    if (!Script) return TEXT("No script component connected. Configure the code editor first.");
    if (!Script->IsRegistered() || !Script->GetWorld()) return TEXT("Script component is not registered in a world.");
    UObject* Object = ResolveTarget();
    if (!IsValid(Object)) return TEXT("Robot target is unavailable.");
    if (!Cast<IRobotControl>(Object)) return TEXT("Robot target does not implement IRobotControl.");
    return FString();
}

bool UTavernCodeEditorSession::BindInterpreter(UTavernScriptComponent* Component, UObject* RobotTarget)
{
    check(IsInGameThread());
    UTavernScriptComponent* Current = Interpreter.Get();
    UObject* NewTarget = RobotTarget ? RobotTarget : IsValid(Component) ? Component->GetOwner() : nullptr;
    if (Current && Current->GetScriptResult().State == ETavernScriptState::Running
        && (Current != Component || ResolveTarget() != NewTarget))
    {
        Notice = TEXT("Stop the running program before changing the editor target.");
        return false;
    }
    Interpreter = Component;
    Target = RobotTarget;
    bExplicitTarget = RobotTarget != nullptr;
    Notice.Reset();
    return ConnectionError().IsEmpty();
}

bool UTavernCodeEditorSession::RunSource(const FString& Source)
{
    check(IsInGameThread());
    if (PendingAction != EProgramAction::None) { ProgramNotice(TEXT("Confirm or cancel the program operation before Run."), true); return false; }
    UTavernScriptComponent* Script = Interpreter.Get();
    if (Script && Script->GetScriptResult().State == ETavernScriptState::Running)
    {
        Notice = TEXT("Program is already running. Press Stop before running again.");
        return false;
    }
    Notice = ConnectionError();
    if (!Notice.IsEmpty()) return false;
    UpdateDraft(DraftName, Source);
    // Pass the exact text to the existing parser/runtime; do not trim or rewrite indentation.
    return Script->StartScript(Source, ResolveTarget());
}

void UTavernCodeEditorSession::Stop()
{
    check(IsInGameThread());
    Notice.Reset();
    if (UTavernScriptComponent* Script = Interpreter.Get()) Script->StopScript();
}

FTavernCodeEditorView UTavernCodeEditorSession::GetView() const
{
    FTavernCodeEditorView View;
    const UTavernScriptComponent* Script = Interpreter.Get();
    if (Script) View.Result = Script->GetScriptResult();
    else
    {
        View.Result.State = ETavernScriptState::Error;
        View.Result.Message = ConnectionError();
    }
    const FString Connection = ConnectionError();
    View.bCanRun = Connection.IsEmpty() && View.Result.State != ETavernScriptState::Running && PendingAction == EProgramAction::None;
    // A disappearing target must not disable cancellation of a still-live interpreter.
    View.bCanStop = Script && View.Result.State == ETavernScriptState::Running;
    View.StateText = StateLabel(View.Result.State);
    if (View.Result.State == ETavernScriptState::Error && !View.Result.Message.IsEmpty()) View.DiagnosticText = Diagnostic(View.Result);
    else if (!Connection.IsEmpty()) View.DiagnosticText = FText::FromString(Connection);
    else if (View.Result.State == ETavernScriptState::Running) View.DiagnosticText = FText::FromString(Notice);
    return View;
}

bool UTavernCodeEditorSession::IsRunning() const
{
    return Interpreter.IsValid() && Interpreter->GetScriptResult().State == ETavernScriptState::Running;
}

bool UTavernCodeEditorSession::IsDirty() const
{
    return bHasSavedBaseline ? !DraftName.Equals(SavedName, ESearchCase::CaseSensitive)
        || !DraftSource.Equals(SavedSource, ESearchCase::CaseSensitive) : !DraftName.IsEmpty() || !DraftSource.IsEmpty();
}

void UTavernCodeEditorSession::ProgramNotice(const FString& Message, bool bError)
{
    ProgramMessage = Message; bProgramMessageError = bError;
    ProgramMessageSerial = ProgramMessageSerial == MAX_int32 ? 1 : ProgramMessageSerial + 1;
}

void UTavernCodeEditorSession::InitializeProgramLibrary()
{
    if (ProgramLibrary) return;
    ProgramLibrary = NewObject<UTavernProgramLibrary>(this);
    ReloadPrograms();
}

bool UTavernCodeEditorSession::UseProgramLibrary(UTavernProgramLibrary* InLibrary)
{
    if (!IsValid(InLibrary) || IsRunning() || PendingAction != EProgramAction::None) return false;
    ProgramLibrary = InLibrary;
    return ReloadPrograms();
}

bool UTavernCodeEditorSession::ReloadPrograms()
{
    if (IsRunning() || PendingAction != EProgramAction::None)
    { ProgramNotice(TEXT("Stop the program and finish any confirmation before loading the list."), true); return false; }
    if (!ProgramLibrary) ProgramLibrary = NewObject<UTavernProgramLibrary>(this);
    FString Error;
    if (!ProgramLibrary->Reload(Error)) { ProgramNotice(Error, true); return false; }
    ProgramNotice(ProgramLibrary->GetNames().IsEmpty() ? TEXT("No saved programs yet. Use Save to create one.") : TEXT("Saved program list loaded."));
    return true;
}

bool UTavernCodeEditorSession::UpdateDraft(const FString& Name, const FString& Source)
{
    if (DraftName.Equals(Name, ESearchCase::CaseSensitive) && DraftSource.Equals(Source, ESearchCase::CaseSensitive)) return true;
    if (IsRunning()) { ProgramNotice(TEXT("Stop the running program before replacing its source."), true); return false; }
    if (PendingAction != EProgramAction::None)
    {
        PendingAction = EProgramAction::None;
        ProgramNotice(TEXT("Draft changed; the previous confirmation was cancelled."));
    }
    DraftName = Name; DraftSource = Source;
    return true;
}

void UTavernCodeEditorSession::SetPending(EProgramAction Action, const FString& Name)
{
    PendingAction = Action; PendingName = Name;
    PendingDraftName = DraftName; PendingDraftSource = DraftSource;
    PendingLibraryRevision = ProgramLibrary ? ProgramLibrary->GetRevision() : 0;
}

bool UTavernCodeEditorSession::SaveDraft(bool bConfirmed, int32 ExpectedRevision)
{
    FString Error;
    if (!ProgramLibrary->SaveProgram(DraftName, DraftSource, bConfirmed, ExpectedRevision, Error))
    { ProgramNotice(Error, true); return false; }
    SavedName = DraftName; SavedSource = DraftSource; bHasSavedBaseline = true;
    ProgramNotice(FString::Printf(TEXT("Saved program '%s'."), *DraftName));
    return true;
}

bool UTavernCodeEditorSession::RequestSave()
{
    if (IsRunning() || PendingAction != EProgramAction::None) { ProgramNotice(TEXT("Stop the program or finish the confirmation before Save."), true); return false; }
    InitializeProgramLibrary();
    FString Error;
    if (!UTavernProgramLibrary::ValidateName(DraftName, Error) || !UTavernProgramLibrary::ValidateSource(DraftSource, Error))
    { ProgramNotice(Error, true); return false; }
    if (!ProgramLibrary->IsWritable()) { ProgramNotice(TEXT("Program library is damaged or incompatible. Load can retry; original SaveGame will not be overwritten."), true); return false; }
    if (ProgramLibrary->Find(DraftName)) { SetPending(EProgramAction::Save, DraftName); return false; }
    return SaveDraft(false, ProgramLibrary->GetRevision());
}

bool UTavernCodeEditorSession::LoadDraft(const FString& Name)
{
    FString Error;
    if (!ProgramLibrary->Reload(Error)) { ProgramNotice(Error, true); return false; }
    const FTavernSavedProgram* Program = ProgramLibrary->Find(Name);
    if (!Program) { ProgramNotice(TEXT("Saved program was not found. Draft was not replaced."), true); return false; }
    DraftName = SavedName = Program->Name; DraftSource = SavedSource = Program->Source;
    bHasSavedBaseline = true; ++DocumentRevision;
    ProgramNotice(FString::Printf(TEXT("Loaded program '%s'."), *DraftName));
    return true;
}

bool UTavernCodeEditorSession::RequestLoad(const FString& Name)
{
    if (IsRunning() || PendingAction != EProgramAction::None) { ProgramNotice(TEXT("Stop the program or finish the confirmation before Load."), true); return false; }
    InitializeProgramLibrary();
    if (!ProgramLibrary->Find(Name)) { ProgramNotice(TEXT("Select an existing saved program, or press Load to refresh the list."), true); return false; }
    if (IsDirty()) { SetPending(EProgramAction::Load, Name); return false; }
    return LoadDraft(Name);
}

void UTavernCodeEditorSession::NewDraft()
{
    DraftName.Reset(); DraftSource.Reset(); SavedName.Reset(); SavedSource.Reset();
    bHasSavedBaseline = false; ++DocumentRevision;
    ProgramNotice(TEXT("New unsaved program. Enter a name and use Save when ready."));
}

bool UTavernCodeEditorSession::RequestNew()
{
    if (IsRunning() || PendingAction != EProgramAction::None) { ProgramNotice(TEXT("Stop the program or finish the confirmation before New."), true); return false; }
    if (IsDirty()) { SetPending(EProgramAction::New); return false; }
    NewDraft(); return true;
}

bool UTavernCodeEditorSession::ConfirmProgramAction()
{
    const EProgramAction Action = PendingAction;
    const FString Name = PendingName;
    const int32 Revision = PendingLibraryRevision;
    PendingAction = EProgramAction::None;
    if (Action == EProgramAction::None) return false;
    if (IsRunning() || !DraftName.Equals(PendingDraftName, ESearchCase::CaseSensitive)
        || !DraftSource.Equals(PendingDraftSource, ESearchCase::CaseSensitive))
    { ProgramNotice(TEXT("Program or draft changed. Operation cancelled; nothing was replaced."), true); return false; }
    if (Action == EProgramAction::Save) return SaveDraft(true, Revision);
    if (Action == EProgramAction::Load) return LoadDraft(Name);
    NewDraft(); return true;
}

void UTavernCodeEditorSession::CancelProgramAction()
{
    PendingAction = EProgramAction::None;
    ProgramNotice(TEXT("Operation cancelled. Draft and saved programs are unchanged."));
}

FTavernProgramEditorView UTavernCodeEditorSession::GetProgramView() const
{
    FTavernProgramEditorView View;
    if (ProgramLibrary) View.Names = ProgramLibrary->GetNames();
    View.LoadedName = bHasSavedBaseline ? SavedName : FString();
    View.bDirty = IsDirty(); View.bPending = PendingAction != EProgramAction::None;
    View.bSourceLocked = IsRunning() || View.bPending;
    View.bCanSave = !View.bSourceLocked && ProgramLibrary && ProgramLibrary->IsWritable();
    View.bCanLoad = View.bCanNew = !View.bSourceLocked;
    if (PendingAction == EProgramAction::Save)
        View.Confirmation = FText::FromString(FString::Printf(TEXT("Overwrite saved program '%s'?"), *PendingName));
    else if (PendingAction == EProgramAction::Load)
        View.Confirmation = FText::FromString(FString::Printf(TEXT("Discard unsaved changes and load '%s'?"), *PendingName));
    else if (PendingAction == EProgramAction::New)
        View.Confirmation = FText::FromString(TEXT("Discard unsaved changes and create a new program?"));
    return View;
}
