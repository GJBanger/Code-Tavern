#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TavernCodeEditorSession.h"
#include "TimerManager.h"
#include "TavernCodeEditorWidget.generated.h"

class UButton;
class UMultiLineEditableTextBox;
class UTextBlock;
class UBorder;
class UScrollBox;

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
    TArray<FString> ConsoleLines;
    FString LastDiagnostic;
    ETavernScriptState LastConsoleState = ETavernScriptState::Idle;
    bool bHasConsoleSnapshot = false;
    FTimerHandle RefreshTimer;
};
