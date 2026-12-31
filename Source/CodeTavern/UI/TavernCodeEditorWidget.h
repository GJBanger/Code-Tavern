#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TavernCodeEditorSession.h"
#include "TimerManager.h"
#include "Components/ComboBoxString.h"
#include "TavernEditorPreferences.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "TavernCodeEditorWidget.generated.h"

class UButton;
class UMultiLineEditableTextBox;
class UTextBlock;
class UBorder;
class UScrollBox;
class UEditableTextBox;
class UCanvasPanel;
class USlider;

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
    void ApplyWindowPreferences(const FTavernEditorPreferences& Values, bool bPersist = false);
    const FTavernEditorPreferences& GetWindowPreferences() const { return Preferences; }
    void SetWindowBounds(FVector2D Position, FVector2D Size);
    void SetPreferencesPersistenceEnabled(bool Value) { bPersistPreferences = Value; }

    // New inherited default: existing WBP instances automatically use the native layout in PIE.
    // False is a reversible opt-out for inspecting the legacy Designer layout.
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Tavern|Code Editor")
    bool bUseNativeLayout = true;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeTick(const FGeometry& Geometry, float Delta) override;
    virtual FReply NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual FReply NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event) override;
    virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& Event) override;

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
    void EnsurePreferences();
    void ApplyTheme();
    void ArrangeWindow();
    void SavePreferences();
    void FinishWindowAction();
    UFUNCTION() void ToggleSettings();
    UFUNCTION() void SelectDark();
    UFUNCTION() void SelectLight();
    UFUNCTION() void ResetPreferences();
    UFUNCTION() void FontChanged(float Value);
    UFUNCTION() FEventReply HeaderDown(FGeometry Geometry, const FPointerEvent& Event);
    UFUNCTION() FEventReply ResizeDown(FGeometry Geometry, const FPointerEvent& Event);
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
    UPROPERTY(Transient) TObjectPtr<UCanvasPanel> WindowCanvas;
    UPROPERTY(Transient) TObjectPtr<UBorder> EditorPanel;
    UPROPERTY(Transient) TObjectPtr<UBorder> HeaderHandle;
    UPROPERTY(Transient) TObjectPtr<UBorder> ResizeHandle;
    UPROPERTY(Transient) TObjectPtr<UBorder> SettingsPanel;
    UPROPERTY(Transient) TObjectPtr<UButton> SettingsButton;
    UPROPERTY(Transient) TObjectPtr<USlider> FontSlider;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> FontValue;
    TArray<TWeakObjectPtr<UTextBlock>> GeneratedOptionLabels;
    FTavernEditorPreferences Preferences;
    TOptional<FTavernEditorPreferences> PendingViewportRestore;
    bool bPreferencesInitialized = false;
    bool bPreferencesDirty = false;
    bool bPersistPreferences = true;
    bool bApplyingPreferences = false;
    enum class EWindowAction : uint8 { None, Move, Resize };
    EWindowAction WindowAction = EWindowAction::None;
    FVector2D PointerStart, PositionStart, SizeStart;
    FVector2D ViewportSize = FVector2D(1280,720);
    float ViewportDPI = 1.f;
    FString PreferencesLoadError;
    FTimerHandle PreferencesTimer;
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
