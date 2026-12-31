#pragma once

#include "CoreMinimal.h"
#include "Components/MultiLineEditableTextBox.h"
#include "TavernCodeInput.generated.h"

class FSlateTextLayout;
class STavernCodeBox;
class FTavernSyntaxMarshaller;
struct FCharacterEvent;
struct FKeyEvent;
struct FGeometry;
class FReply;

/** Existing UMG text-box API, with native editing gestures and a shared text-layout gutter. */
UCLASS()
class CODETAVERN_API UTavernCodeInput : public UMultiLineEditableTextBox
{
    GENERATED_BODY()
public:
    void SetErrorLine(int32 Line);
    int32 GetErrorLine() const { return ErrorLine; }
    int32 GetSourceLineCount() const;
    void ApplyAppearance(bool Light, int32 FontSize);
    bool IsLightTheme() const { return bLightTheme; }
    float GetGutterWidth() const { return 64.f * WidgetStyle.TextStyle.Font.Size / 16.f; }
    static FString NewLineIndent(const FString& Prefix);
    static int32 IndentBackspaceCount(const FString& Prefix);
    FReply HandleCodeCharacter(const FGeometry& Geometry, const FCharacterEvent& Event);
    FReply HandleCodeKey(const FGeometry& Geometry, const FKeyEvent& Event);
    // Native access also lets Automation exercise the actual Slate selection/undo/scroll implementation.
    TSharedPtr<STavernCodeBox> GetCodeBox() const { return CodeBox; }
    TSharedPtr<FSlateTextLayout> GetCodeLayout() const { return CodeLayout; }
    TSharedPtr<FTavernSyntaxMarshaller> GetSyntaxMarshaller() const { return SyntaxMarshaller; }
    virtual void ReleaseSlateResources(bool bReleaseChildren) override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    TSharedPtr<STavernCodeBox> CodeBox;
    TSharedPtr<FSlateTextLayout> CodeLayout;
    TSharedPtr<FTavernSyntaxMarshaller> SyntaxMarshaller;
    int32 ErrorLine = 0;
    bool bLightTheme = false;
};
