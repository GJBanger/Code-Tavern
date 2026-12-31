#include "TavernCodeEditorWidget.h"
#include "TavernCodeInput.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBoxSlot.h"
#include "Engine/World.h"

void UTavernCodeEditorWidget::EnsurePreferences()
{
    if (bPreferencesInitialized) return;
    bPreferencesInitialized = true;
    FTavernEditorPreferencesStorage::Load(Preferences,PreferencesLoadError);
    PendingViewportRestore = Preferences; // Fit to actual UMG viewport when its first geometry becomes available.
}
void UTavernCodeEditorWidget::ApplyWindowPreferences(const FTavernEditorPreferences& Values, bool Persist)
{
    bPreferencesInitialized = true;
    PendingViewportRestore.Reset();
    Preferences = Values.IsValid() ? Values : FTavernEditorPreferences();
    Preferences.Fit(ViewportSize,ViewportDPI);
    ApplyTheme(); ArrangeWindow();
    if (Persist) { bPreferencesDirty = true; SavePreferences(); }
}
void UTavernCodeEditorWidget::SavePreferences()
{
    if (auto* World = GetWorld()) World->GetTimerManager().ClearTimer(PreferencesTimer);
    if (!bPreferencesDirty || IsDesignTime()) return;
    if (!bPersistPreferences) { bPreferencesDirty = false; return; }
    FString Error;
    if (FTavernEditorPreferencesStorage::Save(Preferences,Error)) bPreferencesDirty = false;
    else AppendConsole(TEXT("[Settings / Error] ") + Error);
}
void UTavernCodeEditorWidget::ToggleSettings()
{
    if (SettingsPanel) SettingsPanel->SetVisibility(SettingsPanel->GetVisibility() == ESlateVisibility::Collapsed
        ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}
void UTavernCodeEditorWidget::SelectDark() { auto Next = Preferences; Next.bLight = false; ApplyWindowPreferences(Next,true); }
void UTavernCodeEditorWidget::SelectLight() { auto Next = Preferences; Next.bLight = true; ApplyWindowPreferences(Next,true); }
void UTavernCodeEditorWidget::ResetPreferences() { ApplyWindowPreferences(FTavernEditorPreferences(),true); }
void UTavernCodeEditorWidget::FontChanged(float Value)
{
    if (bApplyingPreferences || !FMath::IsFinite(Value)) return;
    const int32 NewSize = FMath::Clamp(FMath::RoundToInt(Value),12,24);
    if (NewSize == Preferences.FontSize) return;
    Preferences.FontSize = NewSize;
    ApplyTheme(); bPreferencesDirty = true;
    if (auto* World = GetWorld()) World->GetTimerManager().SetTimer(PreferencesTimer,this,&UTavernCodeEditorWidget::SavePreferences,.5f,false);
}
void UTavernCodeEditorWidget::ApplyTheme()
{
    if (!NativeRoot || !WidgetTree) return;
    TGuardValue<bool> Applying(bApplyingPreferences,true);
    const auto P = FTavernEditorPalette::Get(Preferences.bLight);
    TArray<UWidget*> Widgets; WidgetTree->GetAllWidgets(Widgets);
    for (auto* Widget : Widgets)
    {
        if (auto* Text = Cast<UTextBlock>(Widget)) if (!Cast<UButton>(Text->GetParent())) Text->SetColorAndOpacity(P.Text);
        if (auto* Border = Cast<UBorder>(Widget))
        {
            const bool Input = Border->GetFName() == TEXT("ConsolePanel");
            Border->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White,6.f,P.Border,1.f));
            Border->SetBrushColor(Input ? P.Input : P.Panel);
        }
        if (auto* Button = Cast<UButton>(Widget))
        {
            const bool Run = Button == RunButton, Confirm = Button == ConfirmButton;
            FLinearColor Normal = P.Button, Hover = P.Hover, Foreground = P.Text;
            if (Button->GetFName() == (Preferences.bLight ? TEXT("LightThemeButton") : TEXT("DarkThemeButton"))) Normal = P.Selection;
            if (Run) { Normal = Preferences.bLight ? P.Success : FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("3ED6A0"))); Hover = Normal * 1.1f; Foreground = Preferences.bLight ? FLinearColor::White : FLinearColor(.003f,.01f,.005f); }
            if (Confirm) { Normal = Preferences.bLight ? P.Warning : FLinearColor(.17f,.09f,.025f); Hover = Normal * 1.2f; Foreground = FLinearColor::White; }
            auto Style = Button->GetStyle();
            Style.SetNormal(FSlateRoundedBoxBrush(Normal,6.f)).SetHovered(FSlateRoundedBoxBrush(Hover,6.f));
            Style.SetPressed(FSlateRoundedBoxBrush(Normal,6.f)).SetDisabled(FSlateRoundedBoxBrush(Run || Confirm ? Normal : P.Button,6.f));
            Style.SetNormalForeground(Foreground).SetHoveredForeground(Foreground).SetPressedForeground(Foreground).SetDisabledForeground(P.Muted);
            Button->SetStyle(Style);
            if (auto* Label = Cast<UTextBlock>(Button->GetContent())) Label->SetColorAndOpacity(Foreground);
        }
    }
    if (auto* Input = Cast<UTavernCodeInput>(CodeInput)) Input->ApplyAppearance(Preferences.bLight,Preferences.FontSize);
    if (ProgramNameInput)
    {
        // UE 5.7 forwards this address to Slate; it must remain valid after this function returns.
        auto& Style = ProgramNameInput->WidgetStyle;
        const auto FG = Preferences.bLight ? P.Text : FLinearColor::White;
        Style.SetBackgroundImageNormal(FSlateRoundedBoxBrush(P.Input,4.f,P.Border,1.f));
        Style.SetBackgroundImageHovered(Style.BackgroundImageNormal).SetBackgroundImageFocused(Style.BackgroundImageNormal).SetBackgroundImageReadOnly(Style.BackgroundImageNormal);
        Style.SetForegroundColor(FG).SetFocusedForegroundColor(FG).SetReadOnlyForegroundColor(FG);
        Style.TextStyle.SetColorAndOpacity(FG).SetSelectedBackgroundColor(P.Selection); ProgramNameInput->SetWidgetStyle(Style);
    }
    if (auto* Hint = Cast<UTextBlock>(GetWidgetFromName(TEXT("ProgramNameHint"))))
        Hint->SetColorAndOpacity(Preferences.bLight ? P.Muted : FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("CBD5E1"))));
    if (ProgramList)
    {
        auto Style = ProgramList->GetWidgetStyle();
        Style.ComboButtonStyle.ButtonStyle.SetNormal(FSlateRoundedBoxBrush(P.Button,4.f,P.Border,1.f));
        Style.ComboButtonStyle.ButtonStyle.SetHovered(FSlateRoundedBoxBrush(P.Hover,4.f));
        Style.ComboButtonStyle.ButtonStyle.SetPressed(FSlateRoundedBoxBrush(P.Button,4.f));
        Style.ComboButtonStyle.ButtonStyle.SetNormalForeground(P.Text).SetHoveredForeground(P.Text).SetPressedForeground(P.Text);
        Style.ComboButtonStyle.DownArrowImage.TintColor=P.Text;
        Style.ComboButtonStyle.MenuBorderBrush = FSlateRoundedBoxBrush(P.Panel,4.f);
        ProgramList->SetWidgetStyle(Style);
        auto Item = ProgramList->GetItemStyle();
        Item.SetEvenRowBackgroundBrush(FSlateColorBrush(P.Panel)).SetOddRowBackgroundBrush(FSlateColorBrush(P.Panel));
        Item.SetEvenRowBackgroundHoveredBrush(FSlateColorBrush(P.Hover)).SetOddRowBackgroundHoveredBrush(FSlateColorBrush(P.Hover));
        Item.SetActiveBrush(FSlateColorBrush(P.Selection)).SetInactiveBrush(FSlateColorBrush(P.Selection));
        Item.SetActiveHoveredBrush(FSlateColorBrush(P.Selection)).SetInactiveHoveredBrush(FSlateColorBrush(P.Selection));
        Item.SetTextColor(P.Text).SetSelectedTextColor(P.Text); ProgramList->SetItemStyle(Item);
    }
    for (auto Label : GeneratedOptionLabels) if (Label.IsValid()) Label->SetColorAndOpacity(P.Text);
    if (ConfirmationText) ConfirmationText->SetColorAndOpacity(P.Warning);
    if (ProgramLabel) ProgramLabel->SetColorAndOpacity(P.Muted);
    if (DiagnosticText) DiagnosticText->SetColorAndOpacity(Session && Session->GetView().Result.State == ETavernScriptState::Error ? P.Error : P.Muted);
    if (FontSlider) { FontSlider->SetValue(Preferences.FontSize); FontSlider->SetSliderBarColor(P.Muted); FontSlider->SetSliderHandleColor(P.Text); }
    if (FontValue) FontValue->SetText(FText::AsNumber(Preferences.FontSize));
}
void UTavernCodeEditorWidget::ArrangeWindow()
{
    if (!EditorPanel || !WindowCanvas) return;
    Preferences.Fit(ViewportSize,ViewportDPI);
    auto* PanelSlot = CastChecked<UCanvasPanelSlot>(EditorPanel->Slot);
    PanelSlot->SetPosition(Preferences.Position); PanelSlot->SetSize(Preferences.Size);
    auto* GripSlot = CastChecked<UCanvasPanelSlot>(ResizeHandle->Slot);
    GripSlot->SetPosition(Preferences.Position + Preferences.Size - FVector2D(20,20));
    auto* SettingsSlot = CastChecked<UCanvasPanelSlot>(SettingsPanel->Slot);
    SettingsSlot->SetPosition(Preferences.Position + FVector2D(FMath::Max(0.,Preferences.Size.X - 304.),40));
    const bool Compact = Preferences.Size.Y < 500;
    const bool Pending = ConfirmationPanel && ConfirmationPanel->GetVisibility() != ESlateVisibility::Collapsed;
    EditorPanel->SetPadding(FMargin(Compact ? 8 : 16));
    if (auto* Console = Cast<USizeBox>(GetWidgetFromName(TEXT("ConsoleSize"))))
    {
        Console->SetHeightOverride(Compact ? 48 : 140);
        Console->SetVisibility(Compact && Pending ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    }
    if (auto* Header = GetWidgetFromName(TEXT("ConsoleHeader"))) Header->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (ProgramLabel) ProgramLabel->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (ProgramList) ProgramList->SetVisibility(Compact && Pending ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
    if (auto* CodeSlot = CodeInput ? Cast<UVerticalBoxSlot>(CodeInput->Slot) : nullptr) CodeSlot->SetPadding(FMargin(0,0,0,Compact ? 4 : 12));
    if (CodeInput)
    {
        const FMargin CodePadding = Compact ? FMargin(6,4) : FMargin(12);
        if (CodeInput->WidgetStyle.Padding != CodePadding) { CodeInput->WidgetStyle.Padding=CodePadding; CodeInput->InvalidateLayoutAndVolatility(); }
    }
}
void UTavernCodeEditorWidget::SetWindowBounds(FVector2D Position, FVector2D Size)
{
    if (Position.ContainsNaN() || Size.ContainsNaN()) return;
    PendingViewportRestore.Reset();
    Preferences.Position = Position.ComponentMax(FVector2D::ZeroVector);
    Preferences.Size = Size.ComponentMax(FVector2D(1,1));
    ArrangeWindow();
}
void UTavernCodeEditorWidget::NativeTick(const FGeometry& Geometry, float Delta)
{
    Super::NativeTick(Geometry,Delta);
    if (!WindowCanvas) return;
    const FVector2D Size = Geometry.GetLocalSize();
    const float DPI = Geometry.GetAccumulatedLayoutTransform().GetScale();
    if (Size.X > 0 && Size.Y > 0 && (PendingViewportRestore.IsSet() || Size != ViewportSize || !FMath::IsNearlyEqual(DPI,ViewportDPI)))
    {
        ViewportSize = Size; ViewportDPI = DPI;
        if (PendingViewportRestore.IsSet()) { Preferences=PendingViewportRestore.GetValue(); PendingViewportRestore.Reset(); }
        ArrangeWindow();
        FinishWindowAction(); // A viewport/DPI change ends the old gesture coordinate basis.
    }
}
FEventReply UTavernCodeEditorWidget::HeaderDown(FGeometry, const FPointerEvent& Event)
{
    if (Event.GetEffectingButton() != EKeys::LeftMouseButton) return UWidgetBlueprintLibrary::Unhandled();
    WindowAction = EWindowAction::Move;
    PointerStart = GetCachedGeometry().AbsoluteToLocal(Event.GetScreenSpacePosition());
    PositionStart = Preferences.Position; SizeStart = Preferences.Size;
    auto Reply = UWidgetBlueprintLibrary::Handled(); return UWidgetBlueprintLibrary::CaptureMouse(Reply,this);
}
FEventReply UTavernCodeEditorWidget::ResizeDown(FGeometry Geometry, const FPointerEvent& Event)
{
    auto Reply = HeaderDown(Geometry,Event);
    if (Event.GetEffectingButton() == EKeys::LeftMouseButton) WindowAction = EWindowAction::Resize;
    return Reply;
}
FReply UTavernCodeEditorWidget::NativeOnMouseMove(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if (WindowAction == EWindowAction::None) return Super::NativeOnMouseMove(Geometry,Event);
    if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton)) { FinishWindowAction(); return FReply::Handled(); }
    const FVector2D Delta = FVector2D(Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition())) - PointerStart;
    SetWindowBounds(WindowAction == EWindowAction::Move ? PositionStart + Delta : PositionStart,
        WindowAction == EWindowAction::Resize ? (SizeStart + Delta).ComponentMin(ViewportSize - PositionStart) : SizeStart);
    return FReply::Handled();
}
void UTavernCodeEditorWidget::FinishWindowAction()
{
    if (WindowAction == EWindowAction::None) return;
    WindowAction = EWindowAction::None; bPreferencesDirty = true; SavePreferences();
}
FReply UTavernCodeEditorWidget::NativeOnMouseButtonUp(const FGeometry& Geometry, const FPointerEvent& Event)
{
    if ((WindowAction != EWindowAction::None || HasMouseCapture()) && Event.GetEffectingButton() == EKeys::LeftMouseButton)
    { FinishWindowAction(); return FReply::Handled().ReleaseMouseCapture(); }
    return Super::NativeOnMouseButtonUp(Geometry,Event);
}
void UTavernCodeEditorWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& Event)
{ FinishWindowAction(); Super::NativeOnMouseCaptureLost(Event); }
