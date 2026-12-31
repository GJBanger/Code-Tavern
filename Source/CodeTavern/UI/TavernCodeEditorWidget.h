#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TavernCodeEditorSession.h"
#include "TimerManager.h"
#include "Components/ComboBoxString.h"
#include "TavernCodeEditorWidget.generated.h"

class UButton;
class UMultiLineEditableTextBox;
class UTextBlock;
class UBorder;
class UScrollBox;
class UEditableTextBox;

/** Runtime IDE layout; existing Widget Blueprint remains the class/connection asset, never saved by this code. */
UCLASS(Blueprintable)
class CODETAVERN_API UTavernCodeEditorWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    bool InitializeEditor(UTavernScriptComponent* Component, UObject* RobotTarget);
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    void RefreshEditorView();
    UFUNCTION(BlueprintCallable, Category="Tavern|Code Editor")
    void ClearConsole();
    UTavernCodeEditorSession* GetEditorSession() { EnsureSession(); return Session; }

    // New inherited default: existing WBP instances automatically use the native layout in PIE.
    // False is a reversible opt-out for inspecting the legacy Designer layout.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Tavern|Code Editor")
    bool bUseNativeLayout = true;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;

    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UMultiLineEditableTextBox> CodeInput;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> RunButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UButton> StopButton;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> StateText;
    UPROPERTY(meta=(BindWidgetOptional))
    TObjectPtr<UTextBlock> DiagnosticText;
private:
    void EnsureSession();
    void BuildNativeLayout();
    void UpdateConsole(const FTavernCodeEditorView& View);
    void AppendConsole(FString Entry);
    void SyncDraft();
    void RefreshPrograms();
    UFUNCTION() void HandleSave();
    UFUNCTION() void HandleLoad();
    UFUNCTION() void HandleNew();
    UFUNCTION() void HandleConfirm();
    UFUNCTION() void HandleCancel();
    UFUNCTION() void HandleDraftChanged(const FText& Text);
    UFUNCTION() void HandleNameChanged(const FText& Text);
    UFUNCTION() void HandleSelection(FString Name, ESelectInfo::Type SelectionType);
    UFUNCTION() UWidget* MakeProgramOption(FString Name);
    UFUNCTION() ESlateVisibility GetProgramNameHintVisibility() const;
    UFUNCTION()
    void HandleRunClicked();
    UFUNCTION()
    void HandleStopClicked();
    UPROPERTY(Transient)
    TObjectPtr<UTavernCodeEditorSession> Session;
    UPROPERTY(Transient)
    TObjectPtr<UWidget> NativeRoot;
    UPROPERTY(Transient)
    TObjectPtr<UScrollBox> ConsoleScroll;
    UPROPERTY(Transient)
    TObjectPtr<UButton> ClearButton;
    UPROPERTY(Transient)
    TObjectPtr<UBorder> StatePill;
    UPROPERTY(Transient) TObjectPtr<UEditableTextBox> ProgramNameInput;
    UPROPERTY(Transient) TObjectPtr<UComboBoxString> ProgramList;
    UPROPERTY(Transient) TObjectPtr<UButton> SaveButton;
    UPROPERTY(Transient) TObjectPtr<UButton> LoadButton;
    UPROPERTY(Transient) TObjectPtr<UButton> NewButton;
    UPROPERTY(Transient) TObjectPtr<UButton> ConfirmButton;
    UPROPERTY(Transient) TObjectPtr<UButton> CancelButton;
    UPROPERTY(Transient) TObjectPtr<UWidget> ConfirmationPanel;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> ConfirmationText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> ProgramLabel;
    bool bUpdatingDraft = false;
    bool bDraftInitialized = false;
    int32 LastProgramMessage = 0;
    TArray<FString> DisplayedPrograms;
    FString DiagnosticSource;
    int32 DiagnosticLine = 0;
    TArray<FString> ConsoleLines;
    FString LastDiagnostic;
    ETavernScriptState LastConsoleState = ETavernScriptState::Idle;
    bool bHasConsoleSnapshot = false;
    FTimerHandle RefreshTimer;
};
