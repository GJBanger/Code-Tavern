#pragma once

#include "Widgets/Input/SMultiLineEditableTextBox.h"

/** Exposes selection operations already implemented by the same underlying Slate editor. */
class STavernCodeBox : public SMultiLineEditableTextBox
{
public:
    void Construct(const FArguments& Args) { SMultiLineEditableTextBox::Construct(Args); }
    FTextLocation InsertionLocation() const
    {
        return GetSelectedText().IsEmpty() ? GetCursorLocation() : EditableText->GetSelection().GetBeginning();
    }
    FString LineAt(int32 Index) const { FString Line; EditableText->GetTextLine(Index, Line); return Line; }
    void SelectRange(const FTextLocation& A, const FTextLocation& B) { EditableText->SelectText(A, B); }
    FReply SendKey(const FKeyEvent& Event) { return StaticCastSharedPtr<SWidget>(EditableText)->OnKeyDown(FGeometry(), Event); }
    FReply SendCharacter(const FCharacterEvent& Event) { return StaticCastSharedPtr<SWidget>(EditableText)->OnKeyChar(FGeometry(), Event); }
    void TickText(const FGeometry& Geometry) { StaticCastSharedPtr<SWidget>(EditableText)->Tick(Geometry,0.,.016f); }
};
