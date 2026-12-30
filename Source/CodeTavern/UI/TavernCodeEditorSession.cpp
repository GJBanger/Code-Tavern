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
    UTavernScriptComponent* Script = Interpreter.Get();
    if (Script && Script->GetScriptResult().State == ETavernScriptState::Running)
    {
        Notice = TEXT("Program is already running. Press Stop before running again.");
        return false;
    }
    Notice = ConnectionError();
    if (!Notice.IsEmpty()) return false;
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
    View.bCanRun = Connection.IsEmpty() && View.Result.State != ETavernScriptState::Running;
    // A disappearing target must not disable cancellation of a still-live interpreter.
    View.bCanStop = Script && View.Result.State == ETavernScriptState::Running;
    View.StateText = StateLabel(View.Result.State);
    if (View.Result.State == ETavernScriptState::Error && !View.Result.Message.IsEmpty()) View.DiagnosticText = Diagnostic(View.Result);
    else if (!Connection.IsEmpty()) View.DiagnosticText = FText::FromString(Connection);
    else if (View.Result.State == ETavernScriptState::Running) View.DiagnosticText = FText::FromString(Notice);
    return View;
}
