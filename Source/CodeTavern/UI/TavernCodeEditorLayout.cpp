#include "TavernCodeEditorWidget.h"
#include "TavernCodeInput.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Misc/Paths.h"
#include "Styling/CoreStyle.h"
#include "Fonts/CompositeFont.h"

namespace
{
FLinearColor Color(const TCHAR* Hex) { return FLinearColor::FromSRGBColor(FColor::FromHex(Hex)); }
}

void UTavernCodeEditorWidget::BuildNativeLayout()
{
    if (NativeRoot && WidgetTree->RootWidget == NativeRoot) return;
    EnsurePreferences();
    // Reuse the five bound controls and their source text/event identities where available.
    // All changes affect this transient widget instance; the Blueprint template/package is never saved.
    if (!Cast<UTavernCodeInput>(CodeInput))
    {
        // Upgrade only the transient instance. Keep the public UMG field type, text and Blueprint event delegates.
        UMultiLineEditableTextBox* Previous = CodeInput;
        FString Source;
        if (Previous)
        {
            Source = Previous->GetText().ToString();
            Previous->RemoveFromParent();
            Previous->Rename(*MakeUniqueObjectName(WidgetTree, Previous->GetClass(), TEXT("LegacyCodeInput")).ToString(),
                WidgetTree, REN_DontCreateRedirectors | REN_DoNotDirty);
        }
        auto* Input = WidgetTree->ConstructWidget<UTavernCodeInput>(UTavernCodeInput::StaticClass(), TEXT("CodeInput"));
        Input->SetText(FText::FromString(Source));
        if (Previous) { Input->OnTextChanged = Previous->OnTextChanged; Input->OnTextCommitted = Previous->OnTextCommitted; }
        CodeInput = Input;
    }
    if (!RunButton) RunButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("RunButton"));
    if (!StopButton) StopButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("StopButton"));
    if (!StateText) StateText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("StateText"));
    if (!DiagnosticText) DiagnosticText = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), TEXT("DiagnosticText"));
    UWidget* Controls[] = {CodeInput.Get(), RunButton.Get(), StopButton.Get(), StateText.Get(), DiagnosticText.Get()};
    for (UWidget* Control : Controls)
    {
        Control->RemoveFromParent();
        Control->SetVisibility(ESlateVisibility::Visible);
        Control->SetRenderOpacity(1);
        Control->SetRenderTransform(FWidgetTransform());
    }

    auto Label = [&](FName Name, const TCHAR* Text, int32 Size, const TCHAR* Hex)
    {
        UTextBlock* Block = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
        Block->SetText(FText::FromString(Text));
        Block->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), Size));
        Block->SetColorAndOpacity(Color(Hex));
        return Block;
    };
    auto Surface = [&](FName Name, const TCHAR* Hex, float Radius, FMargin SurfacePadding)
    {
        UBorder* Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
        Border->SetBrush(FSlateRoundedBoxBrush(FLinearColor::White, Radius));
        Border->SetBrushColor(Color(Hex));
        Border->SetPadding(SurfacePadding);
        Border->SetContentColorAndOpacity(FLinearColor::White);
        return Border;
    };
    auto Button = [&](UButton* Control, const TCHAR* Text, const TCHAR* Normal, const TCHAR* Hover, const TCHAR* Foreground)
    {
        FButtonStyle Style;
        Style.SetNormal(FSlateRoundedBoxBrush(Color(Normal), 6.f));
        Style.SetHovered(FSlateRoundedBoxBrush(Color(Hover), 6.f));
        Style.SetPressed(FSlateRoundedBoxBrush(Color(Normal), 6.f));
        Style.SetDisabled(FSlateRoundedBoxBrush(Color(TEXT("202A38")), 6.f));
        Style.SetNormalPadding(FMargin(10, 4));
        Style.SetPressedPadding(FMargin(10, 5, 10, 3));
        Control->SetStyle(Style);
        Control->SetContent(Label(NAME_None, Text, 12, Foreground));
    };

    UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("EditorCanvas"));
    WindowCanvas = Canvas;
    Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    UBorder* Panel = Surface(TEXT("EditorPanel"), TEXT("151C27"), 10.f, FMargin(16));
    EditorPanel = Panel;
    UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel);
    PanelSlot->SetPosition(FVector2D(20, 20)); PanelSlot->SetSize(FVector2D(496, 680));
    UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EditorColumn"));
    Panel->SetContent(Column);

    UTextBlock* Title = Label(TEXT("EditorTitle"), TEXT("Code Tavern"), 24, TEXT("E6EDF7"));
    Title->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 24));
    HeaderHandle = Surface(TEXT("EditorHeaderHandle"),TEXT("151C27"),0.f,FMargin(0));
    HeaderHandle->OnMouseButtonDownEvent.BindDynamic(this,&UTavernCodeEditorWidget::HeaderDown);
    HeaderHandle->SetCursor(EMouseCursor::CardinalCross);
    auto* HeaderRow = WidgetTree->ConstructWidget<UHorizontalBox>();
    HeaderHandle->SetContent(HeaderRow);
    HeaderRow->AddChildToHorizontalBox(Title)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    SettingsButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("SettingsButton"));
    Button(SettingsButton,TEXT("\u2699"),TEXT("2A3547"),TEXT("3A485D"),TEXT("E6EDF7"));
    SettingsButton->SetToolTipText(FText::FromString(TEXT("Editor settings")));
    SettingsButton->OnClicked.AddUniqueDynamic(this,&UTavernCodeEditorWidget::ToggleSettings);
    HeaderRow->AddChildToHorizontalBox(SettingsButton);
    Column->AddChildToVerticalBox(HeaderHandle)->SetPadding(FMargin(0,0,0,2));
    UHorizontalBox* Toolbar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EditorToolbar"));
    Column->AddChildToVerticalBox(Toolbar)->SetPadding(FMargin(0, 0, 0, 8));
    Button(RunButton, TEXT("Run"), TEXT("3ED6A0"), TEXT("68E8BA"), TEXT("081811"));
    Button(StopButton, TEXT("Stop"), TEXT("2A3547"), TEXT("3A485D"), TEXT("E6EDF7"));
    Toolbar->AddChildToHorizontalBox(RunButton)->SetPadding(FMargin(0, 0, 8, 0));
    Toolbar->AddChildToHorizontalBox(StopButton);
    StatePill = Surface(TEXT("StatePill"), TEXT("202A39"), 6.f, FMargin(10, 6));
    StateText->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 12));
    StatePill->SetContent(StateText);
    UHorizontalBoxSlot* StatusSlot = Toolbar->AddChildToHorizontalBox(StatePill);
    StatusSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    StatusSlot->SetHorizontalAlignment(HAlign_Right);
    StatusSlot->SetVerticalAlignment(VAlign_Center);
    UHorizontalBox* Programs = WidgetTree->ConstructWidget<UHorizontalBox>();
    Column->AddChildToVerticalBox(Programs)->SetPadding(FMargin(0, 0, 0, 4));
    ProgramNameInput = WidgetTree->ConstructWidget<UEditableTextBox>(UEditableTextBox::StaticClass(), TEXT("ProgramNameInput"));
    // Slate fades native hint text to 35% alpha. Use a presentation-only overlay for an exact, readable color.
    ProgramNameInput->SetHintText(FText::GetEmpty());
    FEditableTextBoxStyle NameStyle = ProgramNameInput->WidgetStyle;
    NameStyle.SetBackgroundImageNormal(FSlateRoundedBoxBrush(Color(TEXT("0B111A")), 4.f));
    NameStyle.SetBackgroundImageHovered(NameStyle.BackgroundImageNormal);
    NameStyle.SetBackgroundImageFocused(NameStyle.BackgroundImageNormal);
    NameStyle.SetBackgroundImageReadOnly(NameStyle.BackgroundImageNormal);
    NameStyle.SetForegroundColor(Color(TEXT("FFFFFF")));
    NameStyle.SetReadOnlyForegroundColor(Color(TEXT("FFFFFF")));
    NameStyle.SetFocusedForegroundColor(Color(TEXT("FFFFFF")));
    NameStyle.SetTextStyle(FTextBlockStyle().SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 12))
        .SetColorAndOpacity(Color(TEXT("FFFFFF"))));
    ProgramNameInput->SetWidgetStyle(NameStyle);
    UOverlay* NameField = WidgetTree->ConstructWidget<UOverlay>();
    Programs->AddChildToHorizontalBox(NameField)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    NameField->AddChildToOverlay(ProgramNameInput)->SetHorizontalAlignment(HAlign_Fill);
    UTextBlock* NameHint = Label(TEXT("ProgramNameHint"), TEXT("Program name"), 12, TEXT("CBD5E1"));
    NameHint->VisibilityDelegate.BindUFunction(this, GET_FUNCTION_NAME_CHECKED(UTavernCodeEditorWidget, GetProgramNameHintVisibility));
    UOverlaySlot* HintSlot = NameField->AddChildToOverlay(NameHint);
    HintSlot->SetPadding(NameStyle.Padding);
    HintSlot->SetVerticalAlignment(VAlign_Center);
    auto ProgramButton = [&](const TCHAR* Name, const TCHAR* Text)
    {
        UButton* B = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
        Button(B, Text, TEXT("2A3547"), TEXT("3A485D"), TEXT("E6EDF7"));
        Programs->AddChildToHorizontalBox(B)->SetPadding(FMargin(4, 0, 0, 0));
        return B;
    };
    SaveButton = ProgramButton(TEXT("SaveButton"), TEXT("Save"));
    LoadButton = ProgramButton(TEXT("LoadButton"), TEXT("Load"));
    NewButton = ProgramButton(TEXT("NewButton"), TEXT("New"));
    ProgramList = WidgetTree->ConstructWidget<UComboBoxString>(UComboBoxString::StaticClass(), TEXT("ProgramList"));
    ProgramList->OnGenerateWidgetEvent.BindDynamic(this, &UTavernCodeEditorWidget::MakeProgramOption);
    FComboBoxStyle ComboStyle = ProgramList->GetWidgetStyle();
    ComboStyle.ComboButtonStyle.ButtonStyle.SetNormal(FSlateRoundedBoxBrush(Color(TEXT("202A39")), 4.f));
    ComboStyle.ComboButtonStyle.ButtonStyle.SetHovered(FSlateRoundedBoxBrush(Color(TEXT("303E52")), 4.f));
    ComboStyle.ComboButtonStyle.MenuBorderBrush = FSlateRoundedBoxBrush(Color(TEXT("202A39")), 4.f);
    ComboStyle.ComboButtonStyle.ButtonStyle.SetNormalPadding(FMargin(6, 3));
    ProgramList->SetWidgetStyle(ComboStyle);
    ProgramList->SetToolTipText(FText::FromString(TEXT("Select a saved program to load. Load retries reading the library when no program is selected.")));
    Column->AddChildToVerticalBox(ProgramList)->SetPadding(FMargin(0, 0, 0, 4));
    UVerticalBox* Confirmation = WidgetTree->ConstructWidget<UVerticalBox>();
    ConfirmationPanel = Confirmation;
    Column->AddChildToVerticalBox(Confirmation);
    ConfirmationText = Label(TEXT("ConfirmationText"), TEXT(""), 12, TEXT("F4C36B"));
    ConfirmationText->SetAutoWrapText(true);
    Confirmation->AddChildToVerticalBox(ConfirmationText);
    UHorizontalBox* Actions = WidgetTree->ConstructWidget<UHorizontalBox>();
    Confirmation->AddChildToVerticalBox(Actions)->SetPadding(FMargin(0, 4, 0, 4));
    ConfirmButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ConfirmButton"));
    CancelButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("CancelButton"));
    Button(ConfirmButton, TEXT("Confirm"), TEXT("72562B"), TEXT("94703A"), TEXT("FFFFFF"));
    Button(CancelButton, TEXT("Cancel"), TEXT("2A3547"), TEXT("3A485D"), TEXT("E6EDF7"));
    Actions->AddChildToHorizontalBox(ConfirmButton)->SetPadding(FMargin(0, 0, 6, 0));
    Actions->AddChildToHorizontalBox(CancelButton);
    Confirmation->SetVisibility(ESlateVisibility::Collapsed);
    ProgramLabel = Label(TEXT("ProgramLabel"), TEXT("PROGRAM"), 10, TEXT("94A3B8"));
    Column->AddChildToVerticalBox(ProgramLabel)->SetPadding(FMargin(0, 0, 0, 4));

    TSharedRef<FCompositeFont> MonoFont = MakeShared<FCompositeFont>(FName(TEXT("Mono")),
        FPaths::EngineContentDir() / TEXT("Slate/Fonts/DroidSansMono.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
    FSlateFontInfo Mono(MonoFont, 16, FName(TEXT("Mono")));
    FTextBlockStyle TextStyle;
    TextStyle.SetFont(Mono).SetColorAndOpacity(Color(TEXT("E6EDF7")));
    FEditableTextBoxStyle InputStyle = CodeInput->WidgetStyle;
    InputStyle.SetBackgroundImageNormal(FSlateRoundedBoxBrush(Color(TEXT("0B111A")), 6.f));
    InputStyle.SetBackgroundImageHovered(FSlateRoundedBoxBrush(Color(TEXT("101927")), 6.f));
    InputStyle.SetBackgroundImageFocused(FSlateRoundedBoxBrush(Color(TEXT("101927")), 6.f));
    InputStyle.SetBackgroundImageReadOnly(FSlateRoundedBoxBrush(Color(TEXT("0B111A")), 6.f));
    InputStyle.SetForegroundColor(Color(TEXT("E6EDF7")));
    InputStyle.SetReadOnlyForegroundColor(Color(TEXT("E6EDF7")));
    InputStyle.SetFocusedForegroundColor(Color(TEXT("E6EDF7")));
    InputStyle.SetPadding(FMargin(12));
    InputStyle.SetTextStyle(TextStyle);
    CodeInput->WidgetStyle = InputStyle;
    CodeInput->SetTextStyle(TextStyle);
    CodeInput->SetForegroundColor(Color(TEXT("E6EDF7")));
    CodeInput->SetHintText(FText::FromString(TEXT("Write or paste your program here...")));
    CodeInput->SetAutoWrapText(false);
    CodeInput->SetMargin(FMargin(64, 0, 0, 0)); // Reserved gutter inside the same text layout, never part of the source.
    UVerticalBoxSlot* CodeSlot = Column->AddChildToVerticalBox(CodeInput);
    CodeSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    CodeSlot->SetPadding(FMargin(0, 0, 0, 12));

    UHorizontalBox* ConsoleHeader = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("ConsoleHeader"));
    Column->AddChildToVerticalBox(ConsoleHeader)->SetPadding(FMargin(0, 0, 0, 6));
    UHorizontalBoxSlot* ConsoleLabelSlot = ConsoleHeader->AddChildToHorizontalBox(Label(TEXT("ConsoleLabel"), TEXT("CONSOLE / DIAGNOSTICS"), 10, TEXT("94A3B8")));
    ConsoleLabelSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill)); ConsoleLabelSlot->SetVerticalAlignment(VAlign_Center);
    ClearButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("ClearConsoleButton"));
    Button(ClearButton, TEXT("Clear"), TEXT("202A39"), TEXT("303E52"), TEXT("B8C7DA"));
    ConsoleHeader->AddChildToHorizontalBox(ClearButton);
    USizeBox* ConsoleSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("ConsoleSize"));
    ConsoleSize->SetHeightOverride(140);
    Column->AddChildToVerticalBox(ConsoleSize);
    UBorder* Console = Surface(TEXT("ConsolePanel"), TEXT("0B111A"), 6.f, FMargin(10));
    ConsoleSize->SetContent(Console);
    ConsoleScroll = WidgetTree->ConstructWidget<UScrollBox>(UScrollBox::StaticClass(), TEXT("ConsoleScroll"));
    Console->SetContent(ConsoleScroll);
    Mono.Size = 13;
    DiagnosticText->SetFont(Mono);
    DiagnosticText->SetAutoWrapText(true);
    DiagnosticText->SetColorAndOpacity(Color(TEXT("B8C7DA")));
    DiagnosticText->SetMinDesiredWidth(0);
    DiagnosticText->SetShadowOffset(FVector2D::ZeroVector);
    ConsoleScroll->AddChild(DiagnosticText);

    ResizeHandle = Surface(TEXT("EditorResizeHandle"),TEXT("202A39"),3.f,FMargin(0));
    ResizeHandle->SetContent(Label(TEXT("ResizeMarker"),TEXT("\u25e2"),16,TEXT("94A3B8")));
    ResizeHandle->SetCursor(EMouseCursor::ResizeSouthEast);
    ResizeHandle->SetToolTipText(FText::FromString(TEXT("Drag to resize editor")));
    ResizeHandle->OnMouseButtonDownEvent.BindDynamic(this,&UTavernCodeEditorWidget::ResizeDown);
    Canvas->AddChildToCanvas(ResizeHandle)->SetSize(FVector2D(20,20));
    SettingsPanel = Surface(TEXT("EditorSettingsPanel"),TEXT("151C27"),6.f,FMargin(12));
    Canvas->AddChildToCanvas(SettingsPanel)->SetSize(FVector2D(296,168));
    auto* SettingsColumn = WidgetTree->ConstructWidget<UVerticalBox>(); SettingsPanel->SetContent(SettingsColumn);
    SettingsColumn->AddChildToVerticalBox(Label(TEXT("SettingsTitle"),TEXT("EDITOR SETTINGS"),12,TEXT("E6EDF7")));
    auto* ThemeRow = WidgetTree->ConstructWidget<UHorizontalBox>(); SettingsColumn->AddChildToVerticalBox(ThemeRow)->SetPadding(FMargin(0,8,0,8));
    auto* Dark = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("DarkThemeButton"));
    auto* Light = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("LightThemeButton"));
    Button(Dark,TEXT("Dark"),TEXT("2A3547"),TEXT("3A485D"),TEXT("E6EDF7"));
    Button(Light,TEXT("Light"),TEXT("2A3547"),TEXT("3A485D"),TEXT("E6EDF7"));
    Dark->OnClicked.AddUniqueDynamic(this,&UTavernCodeEditorWidget::SelectDark);
    Light->OnClicked.AddUniqueDynamic(this,&UTavernCodeEditorWidget::SelectLight);
    ThemeRow->AddChildToHorizontalBox(Dark)->SetPadding(FMargin(0,0,8,0)); ThemeRow->AddChildToHorizontalBox(Light);
    auto* FontRow = WidgetTree->ConstructWidget<UHorizontalBox>(); SettingsColumn->AddChildToVerticalBox(FontRow)->SetPadding(FMargin(0,0,0,8));
    FontRow->AddChildToHorizontalBox(Label(TEXT("FontLabel"),TEXT("Font  "),12,TEXT("E6EDF7")));
    FontSlider = WidgetTree->ConstructWidget<USlider>(USlider::StaticClass(),TEXT("EditorFontSlider"));
    FontSlider->SetMinValue(12); FontSlider->SetMaxValue(24); FontSlider->SetStepSize(1);
    FontSlider->OnValueChanged.AddUniqueDynamic(this,&UTavernCodeEditorWidget::FontChanged);
    FontRow->AddChildToHorizontalBox(FontSlider)->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
    FontValue = Label(TEXT("FontValue"),TEXT("16"),12,TEXT("E6EDF7")); FontRow->AddChildToHorizontalBox(FontValue)->SetPadding(FMargin(8,0,0,0));
    auto* Reset = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(),TEXT("ResetEditorDefaultsButton"));
    Button(Reset,TEXT("Reset to Defaults"),TEXT("2A3547"),TEXT("3A485D"),TEXT("E6EDF7"));
    Reset->OnClicked.AddUniqueDynamic(this,&UTavernCodeEditorWidget::ResetPreferences);
    SettingsColumn->AddChildToVerticalBox(Reset);
    SettingsPanel->SetVisibility(ESlateVisibility::Collapsed);
    NativeRoot = Canvas;
    WidgetTree->RootWidget = Canvas;
    ApplyTheme(); ArrangeWindow();
    bHasConsoleSnapshot = false;
}
