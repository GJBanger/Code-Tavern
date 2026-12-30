#include "TavernCodeEditorWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/MultiLineEditableTextBox.h"
#include "Components/ScaleBox.h"
#include "Components/ScaleBoxSlot.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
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
    // Reuse the five bound controls and their source text/event identities where available.
    // All changes affect this transient widget instance; the Blueprint template/package is never saved.
    if (!CodeInput) CodeInput = WidgetTree->ConstructWidget<UMultiLineEditableTextBox>(UMultiLineEditableTextBox::StaticClass(), TEXT("CodeInput"));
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
        Style.SetNormalPadding(FMargin(16, 8));
        Style.SetPressedPadding(FMargin(16, 9, 16, 7));
        Control->SetStyle(Style);
        Control->SetContent(Label(NAME_None, Text, 14, Foreground));
    };

    UScaleBox* Scale = WidgetTree->ConstructWidget<UScaleBox>(UScaleBox::StaticClass(), TEXT("NativeEditorRoot"));
    Scale->SetStretch(EStretch::ScaleToFit);
    Scale->SetStretchDirection(EStretchDirection::Both);
    Scale->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    USizeBox* Reference = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("EditorReferenceSize"));
    Reference->SetWidthOverride(1280); Reference->SetHeightOverride(720);
    Reference->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Scale->SetContent(Reference);
    UScaleBoxSlot* ScaleSlot = CastChecked<UScaleBoxSlot>(Reference->Slot);
    ScaleSlot->SetHorizontalAlignment(HAlign_Left);
    ScaleSlot->SetVerticalAlignment(VAlign_Top);
    UCanvasPanel* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("EditorCanvas"));
    Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    Reference->SetContent(Canvas);
    UBorder* Panel = Surface(TEXT("EditorPanel"), TEXT("151C27"), 10.f, FMargin(16));
    UCanvasPanelSlot* PanelSlot = Canvas->AddChildToCanvas(Panel);
    PanelSlot->SetPosition(FVector2D(20, 20)); PanelSlot->SetSize(FVector2D(496, 680));
    UVerticalBox* Column = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("EditorColumn"));
    Panel->SetContent(Column);

    UTextBlock* Title = Label(TEXT("EditorTitle"), TEXT("Code Tavern"), 24, TEXT("E6EDF7"));
    Title->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 24));
    Column->AddChildToVerticalBox(Title)->SetPadding(FMargin(0, 0, 0, 2));
    Column->AddChildToVerticalBox(Label(TEXT("EditorSubtitle"), TEXT("ROBOT WORKSPACE  /  pseudo-Python"), 10, TEXT("94A3B8")))->SetPadding(FMargin(0, 0, 0, 14));
    UHorizontalBox* Toolbar = WidgetTree->ConstructWidget<UHorizontalBox>(UHorizontalBox::StaticClass(), TEXT("EditorToolbar"));
    Column->AddChildToVerticalBox(Toolbar)->SetPadding(FMargin(0, 0, 0, 14));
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
    Column->AddChildToVerticalBox(Label(TEXT("ProgramLabel"), TEXT("PROGRAM   /   4 spaces per level"), 10, TEXT("94A3B8")))->SetPadding(FMargin(0, 0, 0, 6));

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
    ConsoleSize->SetHeightOverride(152);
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

    NativeRoot = Scale;
    WidgetTree->RootWidget = Scale;
    bHasConsoleSnapshot = false;
}
