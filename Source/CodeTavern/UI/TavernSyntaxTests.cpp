#include "TavernSyntaxMarshaller.h"
#include "TavernCodeInput.h"
#include "TavernCodeSlate.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Framework/Text/SlateTextLayout.h"
#include "UObject/StrongObjectPtr.h"
#include "Input/Events.h"

namespace TavernSyntaxTests
{
ETavernSyntaxColor At(const FString& Text, const FString& Token)
{
    const int32 Position = Text.Find(Token, ESearchCase::CaseSensitive);
    for (const auto& Span : FTavernSyntaxMarshaller::Tokenize(Text, FTavernCommandCatalog::Defaults()))
        if (Position >= Span.Begin && Position < Span.End) return Span.Color;
    return ETavernSyntaxColor::Text;
}
struct FFixture
{
    TStrongObjectPtr<UTavernCodeInput> Input{NewObject<UTavernCodeInput>()};
    TSharedPtr<SWidget> Slate;
    FFixture() { Input->SetAutoWrapText(false); Input->SetMargin(FMargin(64,0,0,0)); Slate = Input->TakeWidget(); }
    ~FFixture() { Input->ReleaseSlateResources(true); Slate.Reset(); }
    void Text(const FString& Source) { Input->SetText(FText::FromString(Source)); Input->GetCodeBox()->GoTo(ETextLocation::EndOfDocument); }
};
bool HasRun(const FTextLayout& Layout, int32 Line, const TCHAR* Kind)
{
    if (!Layout.GetLineModels().IsValidIndex(Line)) return false;
    for (const auto& Run : Layout.GetLineModels()[Line].Runs)
        if (Run.GetRun()->GetRunInfo().Name.Equals(Kind, ESearchCase::CaseSensitive)) return true;
    return false;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernSyntaxTokensTest, "CodeTavern.UI.Syntax.Tokens",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernSyntaxTokensTest::RunTest(const FString&)
{
    using namespace TavernSyntaxTests;
    using C = ETavernSyntaxColor;
    for (const TCHAR* Keyword : {TEXT("if"),TEXT("else"),TEXT("while"),TEXT("def")})
        TestTrue(Keyword, At(Keyword, Keyword) == C::Keyword);
    const FString Identifiers = TEXT("different iffy elsewhere while_count default move_to remove move2 If WHILE for return True");
    for (const auto& Span : FTavernSyntaxMarshaller::Tokenize(Identifiers, FTavernCommandCatalog::Defaults()))
        TestTrue(TEXT("Whole identifiers, case sensitivity, no invented keywords"), Span.Color == C::Text);
    const FString Literals = TEXT("x = -12 + .5 * 2. / 0.25 == 3 != 4 < 5 <= 6 > 7 >= 8");
    for (const TCHAR* Number : {TEXT("12"),TEXT(".5"),TEXT("2."),TEXT("0.25")}) TestTrue(Number, At(Literals, Number) == C::Number);
    for (const TCHAR* Op : {TEXT("="),TEXT("-"),TEXT("+"),TEXT("*"),TEXT("/"),TEXT("=="),TEXT("!="),TEXT("<"),TEXT("<="),TEXT(">"),TEXT(">=")})
        TestTrue(Op, At(Literals, Op) == C::Operator);
    TestTrue(TEXT("No standalone-dot number"), At(TEXT("."), TEXT(".")) == C::Text);
    TestTrue(TEXT("No exponent syntax invented"), At(TEXT("1e3"), TEXT("e3")) == C::Text);
    TestTrue(TEXT("Built-in command"), At(TEXT("move(1,0)"), TEXT("move")) == C::Builtin);
    TestTrue(TEXT("Declaration"), At(TEXT("def patrol(n):"), TEXT("patrol")) == C::Function);
    TestTrue(TEXT("Call with spaces"), At(TEXT("patrol (200)"), TEXT("patrol")) == C::Function);
    TestTrue(TEXT("Variable is plain"), At(TEXT("patrol = 200"), TEXT("patrol")) == C::Text);
    auto Catalog = FTavernCommandCatalog::Defaults(); FString Error;
    FTavernCommandSignature Signature; Signature.Name = TEXT("test_action");
    Catalog.Add(Signature, Error);
    const auto NativeSpans = FTavernSyntaxMarshaller::Tokenize(TEXT("test_action()"), Catalog);
    TestTrue(TEXT("Native catalog seam recognizes supplied registered names"), !NativeSpans.IsEmpty() && NativeSpans[0].Color == C::Builtin);
    for (C Kind : {C::Text,C::Keyword,C::Number,C::Builtin,C::Function,C::Operator})
    {
        auto Lum = [](FLinearColor V) { return .2126f*V.R+.7152f*V.G+.0722f*V.B; };
        const float L = Lum(FTavernSyntaxMarshaller::Color(Kind));
        const auto Background = FLinearColor::FromSRGBColor(FColor::FromHex(TEXT("0B111A")));
        TestTrue(TEXT("Theme contrast >= 4.5"), (L+.05f)/(Lum(Background)+.05f) >= 4.5f);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernSyntaxLayoutTest, "CodeTavern.UI.Syntax.LayoutEditing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernSyntaxLayoutTest::RunTest(const FString&)
{
    using namespace TavernSyntaxTests;
    FFixture F;
    const FString Exact = TEXT("def patrol(n):\r\n    if n>0:\n        move(n, .5)  \r\n\r\npatrol(200)\n");
    F.Text(Exact);
    auto Layout = F.Input->GetCodeLayout(); Layout->UpdateIfNeeded();
    TestTrue(TEXT("One existing layout contains actual colored keyword runs"), HasRun(*Layout,0,TEXT("Keyword")));
    TestTrue(TEXT("Function declaration run"), HasRun(*Layout,0,TEXT("Function")));
    TestTrue(TEXT("Builtin and number runs"), HasRun(*Layout,2,TEXT("Builtin")) && HasRun(*Layout,2,TEXT("Number")));
    TestEqual(TEXT("Gutter still maps one model per source line"), Layout->GetLineViews().Num(), 6);
    F.Input->SetErrorLine(3);
    TestEqual(TEXT("Error source model preserved"), Layout->GetLineViews()[2].ModelIndex, F.Input->GetErrorLine()-1);
    const double Y = Layout->GetLineViews()[2].Offset.Y;
    Layout->SetVisibleRegion(FVector2D(300,80), FVector2D(80,17));
    TestEqual(TEXT("Same colored layout uses real vertical scroll"), Layout->GetLineViews()[2].Offset.Y, Y-17);
    TestTrue(TEXT("Highlighting and diagnostics do not normalize source"), F.Input->GetText().ToString().Equals(Exact, ESearchCase::CaseSensitive));
    F.Input->GetCodeBox()->SelectRange(FTextLocation(0,0),FTextLocation(0,3));
    TestEqual(TEXT("Selection has plain content, no tags"), F.Input->GetCodeBox()->GetSelectedText().ToString(), FString(TEXT("def")));
    F.Text(TEXT("if 1:"));
    const auto OriginalBox = F.Input->GetCodeBox();
    OriginalBox->SendKey(FKeyEvent(EKeys::Enter,FModifierKeysState(),0u,false,0,0));
    OriginalBox->SendCharacter(FCharacterEvent('\r',FModifierKeysState(),0u,false));
    OriginalBox->SendCharacter(FCharacterEvent('x',FModifierKeysState(),0u,false));
    Layout->UpdateIfNeeded();
    TestTrue(TEXT("Live multiline editing keeps same Slate widget"), OriginalBox == F.Input->GetCodeBox());
    TestEqual(TEXT("Autoindent cursor remains correct with colored runs"), OriginalBox->GetCursorLocation().GetOffset(), 5);
    TestEqual(TEXT("Multiline model and gutter updated"), F.Input->GetSourceLineCount(), 2);
    TestTrue(TEXT("Keyword live update retains styled run"), HasRun(*Layout,0,TEXT("Keyword")));
    const FString BeforeUndo = F.Input->GetText().ToString();
    const FModifierKeysState Ctrl(false,false,true,false,false,false,false,false,false);
    OriginalBox->SendKey(FKeyEvent(EKeys::Z,Ctrl,0u,false,0,0));
    TestTrue(TEXT("Native Undo reverses typed character with marshaller active"),
        !F.Input->GetText().ToString().Equals(BeforeUndo, ESearchCase::CaseSensitive));
    OriginalBox->SendKey(FKeyEvent(EKeys::Y,Ctrl,0u,false,0,0));
    TestTrue(TEXT("Native Redo restores exact edited source"), F.Input->GetText().ToString().Equals(BeforeUndo, ESearchCase::CaseSensitive));
    F.Text(TEXT("x=1"));
    OriginalBox->InsertTextAtCursor(TEXT("\nmove(x, 0)\npatrol(2)"));
    TestTrue(TEXT("Multiline insertion reclassifies built-in and function calls"),
        HasRun(*Layout,1,TEXT("Builtin")) && HasRun(*Layout,2,TEXT("Function")));
    F.Text(TEXT("move(1,0)")); F.Input->SetIsReadOnly(true);
    OriginalBox->SendCharacter(FCharacterEvent('x',FModifierKeysState(),0u,false));
    TestEqual(TEXT("Running/read-only lock unaffected"), F.Input->GetText().ToString(), FString(TEXT("move(1,0)")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernSyntaxCacheTest, "CodeTavern.UI.Syntax.LimitsAndCache",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernSyntaxCacheTest::RunTest(const FString&)
{
    using namespace TavernSyntaxTests;
    FFixture F;
    FString Long;
    for (int32 I=0; I<1000; ++I) Long += TEXT("x = 1\n");
    F.Text(Long);
    auto Marshaller = F.Input->GetSyntaxMarshaller();
    TestFalse(TEXT("Long bounded program highlighted"), Marshaller->IsPlainFallback());
    FString Changed = Long; Changed[3004] = '2'; F.Text(Changed);
    TestEqual(TEXT("Only changed line retokenized"), Marshaller->GetRetokenizedLines(), 1);
    F.Text(TEXT("x=9\n") + Changed);
    TestEqual(TEXT("Insertion reuses unchanged suffix tokens"), Marshaller->GetRetokenizedLines(), 1);
    F.Text(Changed);
    TestEqual(TEXT("Deleting a line reuses suffix"), Marshaller->GetRetokenizedLines(), 0);
    const FString Oversized = FString::ChrN(65537,'x'); F.Text(Oversized);
    TestTrue(TEXT("Oversize has plain fallback"), Marshaller->IsPlainFallback());
    TestTrue(TEXT("Fallback never truncates source"), F.Input->GetText().ToString().Equals(Oversized, ESearchCase::CaseSensitive));
    FString ManyLines; for(int32 I=0;I<4097;++I) ManyLines += TEXT("\n"); F.Text(ManyLines);
    TestTrue(TEXT("Line budget fallback"), Marshaller->IsPlainFallback());
    FString ManyRuns; for(int32 I=0;I<2000;++I) ManyRuns += TEXT("x=1+2\n"); F.Text(ManyRuns);
    TestTrue(TEXT("Run budget fallback"), Marshaller->IsPlainFallback());
    FString Dense; for(int32 I=0;I<600;++I) Dense += TEXT("1+"); F.Text(Dense);
    TestTrue(TEXT("Dense line bounded to one plain run"), F.Input->GetCodeLayout()->GetLineModels()[0].Runs.Num() == 1);
    F.Text(TEXT("move(1,0)"));
    TestFalse(TEXT("Normal highlighting recovers after fallback"), Marshaller->IsPlainFallback());
    TestTrue(TEXT("Colored runs restored"), HasRun(*F.Input->GetCodeLayout(),0,TEXT("Builtin")));
    return true;
}
#endif
