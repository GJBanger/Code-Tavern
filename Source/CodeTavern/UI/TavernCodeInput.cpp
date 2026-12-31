#include "TavernCodeInput.h"
#include "TavernCodeSlate.h"
#include "TavernSyntaxMarshaller.h"
#include "TavernEditorPreferences.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Algo/BinarySearch.h"

namespace
{
class FTavernCodeLayout final : public FSlateTextLayout
{
public:
    FTavernCodeLayout(SWidget* Owner, const FTextBlockStyle& Style, UTavernCodeInput* Input)
        : FSlateTextLayout(Owner, Style), Model(Input) {}
    virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Culling,
        FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override
    {
        const float PaintScale = Geometry.Scale;
        const float Width = Geometry.GetLocalSize().X;
        const int32 Error = Model.IsValid() ? Model->GetErrorLine() : 0;
        const bool Light = Model.IsValid() && Model->IsLightTheme();
        const float GutterWidth = Model.IsValid() ? Model->GetGutterWidth() : 64.f;
        const auto Palette = FTavernEditorPalette::Get(Light);
        const auto& Lines = GetLineViews();
        const int32 FirstVisible = FMath::Max(0, Algo::LowerBoundBy(Lines, 0.0,
            [](const FTextLayout::FLineView& Line) { return Line.Offset.Y; }) - 1);
        // These offsets are maintained by FTextLayout::SetVisibleRegion, including actual scroll and DPI.
        for (int32 I = FirstVisible; I < Lines.Num(); ++I)
        {
            const auto& Line = Lines[I];
            const float Y = Line.Offset.Y / PaintScale;
            const float H = Line.Size.Y / PaintScale;
            if (Y + H < 0) continue;
            if (Y > Geometry.GetLocalSize().Y) break;
            if (Line.ModelIndex + 1 == Error)
                FSlateDrawElement::MakeBox(Elements, Layer,
                    Geometry.ToPaintGeometry(FVector2D(Width, H), FSlateLayoutTransform(FVector2D(0, Y))),
                    FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None,
                    Light ? FLinearColor(1.f,.83f,.81f,.8f) : FLinearColor(.36f, .045f, .035f, .65f));
        }
        // A fixed gutter remains separate when long code scrolls horizontally.
        Elements.PushClip(FSlateClippingZone(Geometry.GetRenderBoundingRect(
            FSlateRect(GutterWidth, 0, Width, Geometry.GetLocalSize().Y))));
        const int32 Highest = FSlateTextLayout::OnPaint(Args, Geometry, Culling, Elements, Layer + 1, Style, bEnabled);
        Elements.PopClip();
        for (int32 I = FirstVisible; I < Lines.Num(); ++I)
        {
            const auto& Line = Lines[I];
            const float Y = Line.Offset.Y / PaintScale;
            if (Y + Line.Size.Y / PaintScale < 0) continue;
            if (Y > Geometry.GetLocalSize().Y) break;
            FSlateDrawElement::MakeText(Elements, Highest + 1,
                Geometry.ToPaintGeometry(FVector2D(GutterWidth - 8, Line.TextHeight / PaintScale), FSlateLayoutTransform(FVector2D(0, Y))),
                FString::FromInt(Line.ModelIndex + 1), GetDefaultTextStyle().Font,
                ESlateDrawEffect::None, Line.ModelIndex + 1 == Error ? Palette.Error : Palette.Muted);
        }
        return Highest + 1;
    }
private:
    TWeakObjectPtr<UTavernCodeInput> Model;
};
}

TSharedRef<SWidget> UTavernCodeInput::RebuildWidget()
{
    CodeLayout.Reset();
    SyntaxMarshaller = MakeShared<FTavernSyntaxMarshaller>();
    SyntaxMarshaller->SetLight(bLightTheme);
    CodeBox = SNew(STavernCodeBox)
        .Marshaller(SyntaxMarshaller)
        .Style(&WidgetStyle).AllowContextMenu(AllowContextMenu).IsReadOnly(GetIsReadOnly())
        .VirtualKeyboardOptions(VirtualKeyboardOptions).VirtualKeyboardDismissAction(VirtualKeyboardDismissAction)
        .CreateSlateTextLayout(FCreateSlateTextLayout::CreateLambda([this](SWidget* Owner, const FTextBlockStyle& Style)
        {
            if (CodeLayout) return FSlateTextLayout::Create(Owner, Style); // Hint text uses a separate plain layout.
            CodeLayout = MakeShared<FTavernCodeLayout>(Owner, Style, this);
            return CodeLayout.ToSharedRef();
        }))
        .OnKeyCharHandler(FOnKeyChar::CreateUObject(this, &UTavernCodeInput::HandleCodeCharacter))
        .OnKeyDownHandler(FOnKeyDown::CreateUObject(this, &UTavernCodeInput::HandleCodeKey))
        .OnTextChanged(BIND_UOBJECT_DELEGATE(FOnTextChanged, HandleOnTextChanged))
        .OnTextCommitted(BIND_UOBJECT_DELEGATE(FOnTextCommitted, HandleOnTextCommitted));
    MyEditableTextBlock = CodeBox;
    return CodeBox.ToSharedRef();
}

void UTavernCodeInput::ApplyAppearance(bool Light, int32 FontSize)
{
    bLightTheme = Light;
    const auto P = FTavernEditorPalette::Get(Light);
    WidgetStyle.TextStyle.Font.Size = FMath::Clamp(FontSize,12,24);
    WidgetStyle.TextStyle.SetColorAndOpacity(P.Text).SetHighlightColor(P.Selection)
        .SetSelectedBackgroundColor(P.Selection).SetHighlightShape(FSlateColorBrush(FLinearColor::White));
    WidgetStyle.SetForegroundColor(P.Text).SetFocusedForegroundColor(P.Text).SetReadOnlyForegroundColor(P.Text);
    WidgetStyle.SetBackgroundImageNormal(FSlateRoundedBoxBrush(P.Input,6.f,P.Border,1.f));
    WidgetStyle.SetBackgroundImageHovered(WidgetStyle.BackgroundImageNormal);
    WidgetStyle.SetBackgroundImageFocused(WidgetStyle.BackgroundImageNormal);
    WidgetStyle.SetBackgroundImageReadOnly(WidgetStyle.BackgroundImageNormal);
    SetMargin(FMargin(GetGutterWidth(),0,0,0));
    if (SyntaxMarshaller) SyntaxMarshaller->SetLight(Light);
    if (CodeBox) { CodeBox->SetStyle(&WidgetStyle); CodeBox->SetTextStyle(&WidgetStyle.TextStyle); }
    SetForegroundColor(P.Text);
}

void UTavernCodeInput::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    CodeBox.Reset(); CodeLayout.Reset(); SyntaxMarshaller.Reset();
}

void UTavernCodeInput::SetErrorLine(int32 Line)
{
    ErrorLine = Line > 0 && Line <= GetSourceLineCount() ? Line : 0;
    if (CodeBox) CodeBox->Invalidate(EInvalidateWidgetReason::Paint);
}

int32 UTavernCodeInput::GetSourceLineCount() const
{
    TArray<FTextRange> Lines;
    FTextRange::CalculateLineRangesFromString(GetText().ToString(), Lines);
    return FMath::Max(1, Lines.Num());
}

FString UTavernCodeInput::NewLineIndent(const FString& Prefix)
{
    int32 Spaces = 0;
    while (Spaces < Prefix.Len() && Prefix[Spaces] == ' ') ++Spaces;
    return FString::ChrN(Spaces + (Prefix.TrimEnd().EndsWith(TEXT(":")) ? 4 : 0), ' ');
}

int32 UTavernCodeInput::IndentBackspaceCount(const FString& Prefix)
{
    if (Prefix.IsEmpty()) return 0;
    for (TCHAR C : Prefix) if (C != ' ') return 0;
    return (Prefix.Len() - 1) % 4 + 1;
}

FReply UTavernCodeInput::HandleCodeCharacter(const FGeometry&, const FCharacterEvent& Event)
{
    if (!CodeBox || GetIsReadOnly() || Event.IsControlDown() || Event.IsAltDown() || Event.IsCommandDown()) return FReply::Unhandled();
    const TCHAR C = Event.GetCharacter();
    if (C == '\t' || C == '\r' || C == '\n') return FReply::Handled(); // Enter/Tab insert once on key-down, just like native Slate Enter.
    const FTextLocation Location = CodeBox->InsertionLocation();
    const FString Prefix = CodeBox->LineAt(Location.GetLineIndex()).Left(Location.GetOffset());
    if (C == '\b' && CodeBox->GetSelectedText().IsEmpty())
    {
        const int32 Count = IndentBackspaceCount(Prefix);
        if (Count > 0)
        {
            CodeBox->SelectRange(FTextLocation(Location.GetLineIndex(), Location.GetOffset() - Count), Location);
            CodeBox->InsertTextAtCursor(FString());
            return FReply::Handled();
        }
    }
    return FReply::Unhandled();
}

FReply UTavernCodeInput::HandleCodeKey(const FGeometry&, const FKeyEvent& Event)
{
    if (CodeBox && !GetIsReadOnly() && Event.GetKey() == EKeys::Enter
        && !Event.IsControlDown() && !Event.IsAltDown() && !Event.IsCommandDown())
    {
        const FTextLocation Location = CodeBox->InsertionLocation();
        const FString Prefix = CodeBox->LineAt(Location.GetLineIndex()).Left(Location.GetOffset());
        CodeBox->InsertTextAtCursor(TEXT("\n") + NewLineIndent(Prefix));
        return FReply::Handled();
    }
    if (CodeBox && !GetIsReadOnly() && Event.GetKey() == EKeys::Tab && !Event.IsShiftDown()
        && !Event.IsControlDown() && !Event.IsAltDown() && !Event.IsCommandDown())
    {
        CodeBox->InsertTextAtCursor(TEXT("    "));
        return FReply::Handled();
    }
    return FReply::Unhandled();
}
