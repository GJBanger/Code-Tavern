#include "TavernSyntaxMarshaller.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Framework/Text/SlateTextRun.h"

namespace
{
bool Alpha(TCHAR C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || C == '_'; }
bool Digit(TCHAR C) { return C >= '0' && C <= '9'; }
bool Equal(const FString& A, const TCHAR* B) { return A.Equals(B, ESearchCase::CaseSensitive); }
}

const TCHAR* FTavernSyntaxMarshaller::Name(ETavernSyntaxColor Kind)
{
    switch (Kind)
    {
    case ETavernSyntaxColor::Keyword: return TEXT("Keyword");
    case ETavernSyntaxColor::Number: return TEXT("Number");
    case ETavernSyntaxColor::Builtin: return TEXT("Builtin");
    case ETavernSyntaxColor::Function: return TEXT("Function");
    case ETavernSyntaxColor::Operator: return TEXT("Operator");
    default: return TEXT("Text");
    }
}

FLinearColor FTavernSyntaxMarshaller::Color(ETavernSyntaxColor Kind, bool Light)
{
    const TCHAR* Hex = TEXT("E6EDF7");
    switch (Kind)
    {
    case ETavernSyntaxColor::Keyword: Hex = TEXT("D8B4FE"); break;
    case ETavernSyntaxColor::Number: Hex = TEXT("FFBD7A"); break;
    case ETavernSyntaxColor::Builtin: Hex = TEXT("67E8F9"); break;
    case ETavernSyntaxColor::Function: Hex = TEXT("93C5FD"); break;
    case ETavernSyntaxColor::Operator: Hex = TEXT("F9A8D4"); break;
    default: break;
    }
    if (Light)
    {
        switch (Kind)
        {
        case ETavernSyntaxColor::Keyword: Hex = TEXT("7E22CE"); break;
        case ETavernSyntaxColor::Number: Hex = TEXT("9A3412"); break;
        case ETavernSyntaxColor::Builtin: Hex = TEXT("0E6378"); break;
        case ETavernSyntaxColor::Function: Hex = TEXT("1D4ED8"); break;
        case ETavernSyntaxColor::Operator: Hex = TEXT("9D174D"); break;
        default: Hex = TEXT("172033"); break;
        }
    }
    return FLinearColor::FromSRGBColor(FColor::FromHex(Hex));
}

TArray<FTavernSyntaxSpan> FTavernSyntaxMarshaller::Tokenize(const FString& Line, const FTavernCommandCatalog& Commands)
{
    TArray<FTavernSyntaxSpan> Spans;
    int32 I = 0;
    bool bAfterDef = false;
    while (I < Line.Len())
    {
        if (Spans.Num() >= MaxSpansPerLine)
            return {{0, Line.Len(), ETavernSyntaxColor::Text}};
        const int32 Begin = I;
        const TCHAR C = Line[I++];
        ETavernSyntaxColor Kind = ETavernSyntaxColor::Text;
        if (Alpha(C))
        {
            while (I < Line.Len() && (Alpha(Line[I]) || Digit(Line[I]))) ++I;
            const FString Identifier = Line.Mid(Begin, I - Begin);
            if (Equal(Identifier, TEXT("if")) || Equal(Identifier, TEXT("else"))
                || Equal(Identifier, TEXT("while")) || Equal(Identifier, TEXT("def"))) Kind = ETavernSyntaxColor::Keyword;
            else
            {
                int32 Next = I;
                while (Next < Line.Len() && (Line[Next] == ' ' || Line[Next] == '\t')) ++Next;
                const bool bCall = Next < Line.Len() && Line[Next] == '(';
                if (Commands.Find(Identifier)) Kind = ETavernSyntaxColor::Builtin;
                else if (bAfterDef || bCall) Kind = ETavernSyntaxColor::Function;
            }
            bAfterDef = Equal(Identifier, TEXT("def"));
        }
        else if (Digit(C) || C == '.')
        {
            I = Begin;
            while (I < Line.Len() && Digit(Line[I])) ++I;
            if (I < Line.Len() && Line[I] == '.')
            {
                ++I;
                while (I < Line.Len() && Digit(Line[I])) ++I;
            }
            const bool bDotOnly = I == Begin + 1 && C == '.';
            Kind = bDotOnly ? ETavernSyntaxColor::Text : ETavernSyntaxColor::Number;
            bAfterDef = false;
        }
        else if (C == '+' || C == '-' || C == '*' || C == '/' || C == '=' || C == '<' || C == '>' || (C == '!' && I < Line.Len() && Line[I] == '='))
        {
            if ((C == '=' || C == '<' || C == '>' || C == '!') && I < Line.Len() && Line[I] == '=') ++I;
            Kind = ETavernSyntaxColor::Operator; bAfterDef = false;
        }
        else if (C != ' ' && C != '\t') bAfterDef = false;
        // Coalesce only plain text; keep complete token ranges for diagnostics/tests and predictable editing.
        if (Kind == ETavernSyntaxColor::Text && !Spans.IsEmpty() && Spans.Last().Color == Kind) Spans.Last().End = I;
        else Spans.Add({Begin, I, Kind});
    }
    return Spans;
}

void FTavernSyntaxMarshaller::SetText(const FString& Source, FTextLayout& Layout)
{
    RetokenizedLines = 0; bPlainFallback = false;
    TArray<FTextRange> Ranges;
    if (Source.Len() <= MaxSource) FTextRange::CalculateLineRangesFromString(Source, Ranges);
    if (Source.Len() > MaxSource || Ranges.Num() > MaxLines)
    {
        Cache.Reset(); bPlainFallback = true;
        FPlainTextLayoutMarshaller::SetText(Source, Layout); return;
    }
    TArray<FString> Text;
    Text.Reserve(Ranges.Num());
    for (const auto& Range : Ranges) Text.Add(Source.Mid(Range.BeginIndex, Range.Len()));
    int32 Prefix = 0, Suffix = 0;
    while (Prefix < Cache.Num() && Prefix < Text.Num() && Cache[Prefix].Text.Equals(Text[Prefix], ESearchCase::CaseSensitive)) ++Prefix;
    while (Suffix < Cache.Num() - Prefix && Suffix < Text.Num() - Prefix
        && Cache[Cache.Num() - Suffix - 1].Text.Equals(Text[Text.Num() - Suffix - 1], ESearchCase::CaseSensitive)) ++Suffix;
    TArray<FLine> Updated;
    Updated.Reserve(Text.Num());
    for (int32 I = 0; I < Text.Num(); ++I)
    {
        if (I < Prefix) Updated.Add(MoveTemp(Cache[I]));
        else if (I >= Text.Num() - Suffix) Updated.Add(MoveTemp(Cache[Cache.Num() - (Text.Num() - I)]));
        else
        {
            FLine Line; Line.Text = MoveTemp(Text[I]); Line.Spans = Tokenize(Line.Text, Commands);
            Updated.Add(MoveTemp(Line)); ++RetokenizedLines;
        }
    }
    Cache = MoveTemp(Updated);
    int32 Runs = 0;
    for (const auto& Line : Cache) Runs += FMath::Max(1, Line.Spans.Num());
    if (Runs > MaxRuns)
    {
        bPlainFallback = true;
        FPlainTextLayoutMarshaller::SetText(Source, Layout); return;
    }
    const auto& Base = static_cast<FSlateTextLayout&>(Layout).GetDefaultTextStyle();
    TArray<FTextLayout::FNewLineData> Lines;
    Lines.Reserve(Cache.Num());
    for (const auto& Line : Cache)
    {
        auto SharedText = MakeShared<FString>(Line.Text);
        TArray<TSharedRef<IRun>> Styled;
        for (const auto& Span : Line.Spans)
        {
            FTextBlockStyle Style = Base;
            Style.SetColorAndOpacity(Color(Span.Color, bLight));
            Styled.Add(FSlateTextRun::Create(FRunInfo(Name(Span.Color)), SharedText, Style, FTextRange(Span.Begin, Span.End)));
        }
        if (Styled.IsEmpty()) Styled.Add(FSlateTextRun::Create(FRunInfo(TEXT("Text")), SharedText, Base));
        Lines.Emplace(SharedText, MoveTemp(Styled));
    }
    Layout.AddLines(Lines);
}
