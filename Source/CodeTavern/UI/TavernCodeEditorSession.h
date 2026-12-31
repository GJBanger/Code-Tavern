#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "../Script/TavernScriptComponent.h"
#include "TavernProgramLibrary.h"
#include "TavernCodeEditorSession.generated.h"

USTRUCT(BlueprintType)
struct CODETAVERN_API FTavernCodeEditorView
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FTavernScriptResult Result;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FText StateText;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    FText DiagnosticText;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    bool bCanRun = false;
    UPROPERTY(BlueprintReadOnly, Category="Code Editor")
    bool bCanStop = false;
};

USTRUCT(BlueprintType)
struct CODETAVERN_API FTavernProgramEditorView
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Programs") TArray<FString> Names;
    UPROPERTY(BlueprintReadOnly, Category="Programs") FString LoadedName;
    UPROPERTY(BlueprintReadOnly, Category="Programs") FText Confirmation;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bDirty = false;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bPending = false;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bCanSave = false;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bCanLoad = false;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bCanNew = false;
    UPROPERTY(BlueprintReadOnly, Category="Programs") bool bSourceLocked = false;
};

/** UI controller only. Owns neither robot nor interpreter; never parses or ticks a program. */
UCLASS(BlueprintType)
class CODETAVERN_API UTavernCodeEditorSession : public UObject
{
    GENERATED_BODY()
public:
    // Null RobotTarget means the script component owner, just like StartScript.
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    bool BindInterpreter(UTavernScriptComponent* Component, UObject* RobotTarget);
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    bool RunSource(const FString& Source);
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    void Stop();
    UFUNCTION(BlueprintPure, Category="Tavern|Code Editor")
    FTavernCodeEditorView GetView() const;
    void InitializeProgramLibrary();
    bool UseProgramLibrary(UTavernProgramLibrary* InLibrary);
    bool UpdateDraft(const FString& Name, const FString& Source);
    bool RequestSave();
    bool RequestLoad(const FString& Name);
    bool RequestNew();
    bool ConfirmProgramAction();
    void CancelProgramAction();
    bool ReloadPrograms();
    FTavernProgramEditorView GetProgramView() const;
    const FString& GetDraftName() const { return DraftName; }
    const FString& GetDraftSource() const { return DraftSource; }
    int32 GetDocumentRevision() const { return DocumentRevision; }
    int32 GetProgramMessageSerial() const { return ProgramMessageSerial; }
    const FString& GetProgramMessage() const { return ProgramMessage; }
    bool IsProgramMessageError() const { return bProgramMessageError; }
private:
    enum class EProgramAction : uint8 { None, Save, Load, New };
    bool IsRunning() const;
    bool IsDirty() const;
    bool SaveDraft(bool bConfirmed, int32 ExpectedRevision);
    bool LoadDraft(const FString& Name);
    void NewDraft();
    void SetPending(EProgramAction Action, const FString& Name = FString());
    void ProgramNotice(const FString& Message, bool bError = false);
    UObject* ResolveTarget() const;
    FString ConnectionError() const;
    TWeakObjectPtr<UTavernScriptComponent> Interpreter;
    TWeakObjectPtr<UObject> Target;
    bool bExplicitTarget = false;
    FString Notice;
    UPROPERTY(Transient) TObjectPtr<UTavernProgramLibrary> ProgramLibrary;
    FString DraftName, DraftSource, SavedName, SavedSource;
    bool bHasSavedBaseline = false;
    EProgramAction PendingAction = EProgramAction::None;
    FString PendingName, PendingDraftName, PendingDraftSource;
    int32 PendingLibraryRevision = 0;
    int32 DocumentRevision = 0;
    int32 ProgramMessageSerial = 0;
    FString ProgramMessage;
    bool bProgramMessageError = false;
};
