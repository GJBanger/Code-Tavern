#include "TavernCodeEditorWidget.h"
#include "TavernCodeInput.h"
#include "TavernCodeSlate.h"
#include "TavernSyntaxMarshaller.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "Engine/World.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Layout/ArrangedChildren.h"
#include "Kismet/GameplayStatics.h"
#include <limits>

namespace TavernWindowTests
{
struct FFixture
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game,false);
    TStrongObjectPtr<UTavernCodeEditorWidget> Widget;
    TSharedPtr<SWidget> Slate;
    FFixture()
    {
        Widget.Reset(CreateWidget<UTavernCodeEditorWidget>(World));
        Widget->SetPreferencesPersistenceEnabled(false);
        Widget->ApplyWindowPreferences(FTavernEditorPreferences());
        Slate = Widget->TakeWidget();
    }
    ~FFixture() { Widget->ReleaseSlateResources(true); Slate.Reset(); Widget.Reset(); World->DestroyWorld(false); }
    template<typename T> T* Find(const TCHAR* Name) { return Cast<T>(Widget->GetWidgetFromName(Name)); }
};
bool GeometryOf(const TSharedRef<SWidget>& Widget,const FGeometry& Geometry,const SWidget* Target,FGeometry& Out,int32 Depth=0)
{
    if (Depth>64) return false;
    if (&Widget.Get()==Target) { Out=Geometry; return true; }
    FArrangedChildren Children(EVisibility::Visible); Widget->ArrangeChildren(Geometry,Children);
    for(int32 I=0;I<Children.Num();++I) if(GeometryOf(Children[I].Widget,Children[I].Geometry,Target,Out,Depth+1)) return true;
    return false;
}
float Contrast(FLinearColor A,FLinearColor B)
{
    auto L=[](FLinearColor C){return .2126f*C.R+.7152f*C.G+.0722f*C.B;};
    return (FMath::Max(L(A),L(B))+.05f)/(FMath::Min(L(A),L(B))+.05f);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWindowAppearance,"CodeTavern.UI.Window.ThemeAndFont",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTavernWindowAppearance::RunTest(const FString&)
{
    using namespace TavernWindowTests;
    FFixture F;
    auto* Input=F.Find<UTavernCodeInput>(TEXT("CodeInput"));
    Input->SetText(FText::FromString(TEXT("def f(x):\r\n    move(x,0)\n")));
    auto Box=Input->GetCodeBox(); Box->GoTo(FTextLocation(1,8));
    const auto Source=Input->GetText().ToString();
    auto* Console=F.Find<UTextBlock>(TEXT("DiagnosticText")); const auto History=Console->GetText().ToString();
    double SmallHeight=0;
    for(bool Light:{true,false}) for(int32 Font:{12,16,24})
    {
        auto Next=F.Widget->GetWindowPreferences(); Next.bLight=Light; Next.FontSize=Font; F.Widget->ApplyWindowPreferences(Next);
        // Slate rebuilds dirty syntax runs on its next Tick, rather than in the desired-size prepass.
        Box->TickText(FGeometry::MakeRoot(FVector2D(400,200),FSlateLayoutTransform()));
        F.Slate->SlatePrepass(1.f);
        auto Layout=Input->GetCodeLayout(); Layout->UpdateIfNeeded();
        if(Font==12) SmallHeight=Layout->GetLineViews()[0].TextHeight;
        if(Font==24) TestTrue(TEXT("Actual line metrics scale with font"),Layout->GetLineViews()[0].TextHeight>SmallHeight);
        Input->SetErrorLine(2);
        TestTrue(TEXT("Same Slate input survives theme/font changes"),Box==Input->GetCodeBox());
        TestTrue(TEXT("Exact mixed newline source preserved"),Input->GetText().ToString().Equals(Source,ESearchCase::CaseSensitive));
        TestEqual(TEXT("Cursor retained"),Box->GetCursorLocation().GetOffset(),8);
        TestEqual(TEXT("Font applied immediately"),Input->WidgetStyle.TextStyle.Font.Size,float(Font));
        TestEqual(TEXT("Line numbers retain source count"),Input->GetSourceLineCount(),3);
        TestEqual(TEXT("Error line retained"),Input->GetErrorLine(),2);
        TestTrue(TEXT("Console history retained"),Console->GetText().ToString().Equals(History,ESearchCase::CaseSensitive));
        auto P=FTavernEditorPalette::Get(Light);
        TestTrue(TEXT("Code contrast"),Contrast(P.Text,P.Input)>=4.5f);
        TestTrue(TEXT("Console contrast"),Contrast(P.Muted,P.Input)>=4.5f);
        for(auto Kind:{ETavernSyntaxColor::Keyword,ETavernSyntaxColor::Number,ETavernSyntaxColor::Builtin,ETavernSyntaxColor::Function,ETavernSyntaxColor::Operator})
            TestTrue(TEXT("Distinct syntax palette contrast"),Contrast(FTavernSyntaxMarshaller::Color(Kind,Light),P.Input)>=4.5f);
        TestTrue(TEXT("Selection color follows theme"),Input->WidgetStyle.TextStyle.SelectedBackgroundColor.GetSpecifiedColor().Equals(P.Selection));
        TestTrue(TEXT("Gutter width follows font"),FMath::IsNearlyEqual(Input->GetGutterWidth(),64.f*Font/16.f));
    }
    F.Find<UButton>(TEXT("SettingsButton"))->OnClicked.Broadcast();
    TestTrue(TEXT("Settings panel opens"),F.Find<UBorder>(TEXT("EditorSettingsPanel"))->GetVisibility()==ESlateVisibility::Visible);
    F.Find<UButton>(TEXT("ResetEditorDefaultsButton"))->OnClicked.Broadcast();
    TestFalse(TEXT("Reset dark"),F.Widget->GetWindowPreferences().bLight);
    TestEqual(TEXT("Reset font"),F.Widget->GetWindowPreferences().FontSize,16);
    TestTrue(TEXT("Reset keeps source"),Input->GetText().ToString().Equals(Source,ESearchCase::CaseSensitive));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWindowBounds,"CodeTavern.UI.Window.BoundsAndInput",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTavernWindowBounds::RunTest(const FString&)
{
    using namespace TavernWindowTests;
    for(auto Physical:{FVector2D(1280,720),FVector2D(1920,1080)}) for(float DPI:{.75f,1.f,1.5f,2.f})
    {
        FTavernEditorPreferences P; P.Position=FVector2D(5000,5000); P.Size=FVector2D(10000,10000);
        const auto Local=Physical/DPI; P.Fit(Local,DPI);
        TestTrue(TEXT("Window fits after resolution/DPI change"),P.Position.X>=0 && P.Position.Y>=0 && P.Position.X+P.Size.X<=Local.X+.01 && P.Position.Y+P.Size.Y<=Local.Y+.01);
        P.Size=FVector2D(1,1); P.Fit(Local,DPI);
        TestTrue(TEXT("Physical minimum width/height"),P.Size.X*DPI>=359.99 && P.Size.Y*DPI>=319.99);
    }
    FFixture F;
    const FGeometry Root=FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform());
    const TSet<FKey> Pressed{EKeys::LeftMouseButton}, Empty;
    const FPointerEvent Down(0,FVector2D(100,50),FVector2D(100,50),Pressed,EKeys::LeftMouseButton,0,FModifierKeysState());
    F.Find<UBorder>(TEXT("EditorHeaderHandle"))->OnMouseButtonDownEvent.Execute(Root,Down);
    const FPointerEvent Move(0,FVector2D(400,150),FVector2D(100,50),Pressed,FKey(),0,FModifierKeysState());
    F.Slate->OnMouseMove(Root,Move);
    TestTrue(TEXT("Header pointer gesture moves window and clamps bottom"),F.Widget->GetWindowPreferences().Position.Equals(FVector2D(320,40)));
    const FPointerEvent Up(0,FVector2D(400,150),FVector2D(400,150),Empty,EKeys::LeftMouseButton,0,FModifierKeysState());
    F.Slate->OnMouseButtonUp(Root,Up);
    const auto Position=F.Widget->GetWindowPreferences().Position;
    F.Slate->OnMouseMove(Root,Down);
    TestTrue(TEXT("Ordinary mouse motion cannot move window"),F.Widget->GetWindowPreferences().Position.Equals(Position));
    F.Find<UBorder>(TEXT("EditorResizeHandle"))->OnMouseButtonDownEvent.Execute(Root,Down);
    const FPointerEvent Resize(0,FVector2D(200,100),FVector2D(100,50),Pressed,FKey(),0,FModifierKeysState());
    F.Slate->OnMouseMove(Root,Resize); F.Slate->OnMouseButtonUp(Root,Up);
    TestTrue(TEXT("Corner resize grows width"),F.Widget->GetWindowPreferences().Size.X>496);
    TestTrue(TEXT("Corner resize keeps top-left"),F.Widget->GetWindowPreferences().Position.Equals(Position));
    TestTrue(TEXT("Corner resize fits available bottom-right"),F.Widget->GetWindowPreferences().Position.Y+F.Widget->GetWindowPreferences().Size.Y<=720);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWindowGeometry,"CodeTavern.UI.Window.CompactGeometry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTavernWindowGeometry::RunTest(const FString&)
{
    using namespace TavernWindowTests; FFixture F;
    for(auto Size:{FVector2D(360,320),FVector2D(496,680),FVector2D(900,700)})
    {
        F.Widget->SetWindowBounds(FVector2D(0,0),Size);
        F.Slate->SlatePrepass(1.f);
        FGeometry Code,Console,Panel;
        const FGeometry Root=FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform());
        GeometryOf(F.Slate.ToSharedRef(),Root,F.Find<UTavernCodeInput>(TEXT("CodeInput"))->GetCachedWidget().Get(),Code);
        GeometryOf(F.Slate.ToSharedRef(),Root,F.Find<UBorder>(TEXT("ConsolePanel"))->GetCachedWidget().Get(),Console);
        GeometryOf(F.Slate.ToSharedRef(),Root,F.Find<UBorder>(TEXT("EditorPanel"))->GetCachedWidget().Get(),Panel);
        TestTrue(TEXT("Editable code has positive height"),Code.GetLocalSize().Y>=24);
        TestTrue(TEXT("Console does not overlap source"),Console.GetAbsolutePosition().Y>=Code.LocalToAbsolute(Code.GetLocalSize()).Y);
        TestTrue(TEXT("Console inside resized window"),Console.LocalToAbsolute(Console.GetLocalSize()).Y<=Panel.LocalToAbsolute(Panel.GetLocalSize()).Y+.1);
        AddInfo(FString::Printf(TEXT("%s code=%s console=%s"),*Size.ToString(),*Code.GetLocalSize().ToString(),*Console.GetLocalSize().ToString()));
    }
    auto Compact=F.Widget->GetWindowPreferences(); Compact.FontSize=24; Compact.Size=FVector2D(360,320);
    F.Widget->ApplyWindowPreferences(Compact);
    F.Widget->GetEditorSession()->UpdateDraft(TEXT("Draft"),TEXT("x=1")); F.Widget->GetEditorSession()->RequestNew(); F.Widget->RefreshEditorView();
    F.Slate->SlatePrepass(1.f); FGeometry Code;
    GeometryOf(F.Slate.ToSharedRef(),FGeometry::MakeRoot(FVector2D(1280,720),FSlateLayoutTransform()),F.Find<UTavernCodeInput>(TEXT("CodeInput"))->GetCachedWidget().Get(),Code);
    TestTrue(TEXT("Font 24 and pending confirmation retain usable compact code area"),Code.GetLocalSize().Y>=48);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernWindowSave,"CodeTavern.UI.Window.PreferencesSaveGame",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FTavernWindowSave::RunTest(const FString&)
{
    FTavernEditorPreferences Out; FString Error;
    auto* Bad=NewObject<UTavernEditorPreferencesSave>();
    TestFalse(TEXT("Unknown version rejected"),FTavernEditorPreferencesStorage::Decode(Bad,Out,Error));
    Bad->Version=1; Bad->Kind=TEXT("CodeTavern.EditorPreferences"); Bad->Values.FontSize=40;
    TestFalse(TEXT("Invalid font rejected"),FTavernEditorPreferencesStorage::Decode(Bad,Out,Error));
    TestEqual(TEXT("Failure recovers defaults"),Out.FontSize,16);
    Bad->Values=FTavernEditorPreferences(); Bad->Values.Position.X=std::numeric_limits<double>::quiet_NaN();
    TestFalse(TEXT("Nonfinite position rejected"),FTavernEditorPreferencesStorage::Decode(Bad,Out,Error));
    TestFalse(TEXT("Unreadable/null data rejected"),FTavernEditorPreferencesStorage::Decode(nullptr,Out,Error));
    const TCHAR* Slot=FTavernEditorPreferencesStorage::Slot(true);
    if(UGameplayStatics::DoesSaveGameExist(Slot,0)) { AddError(TEXT("Existing reserved settings automation slot preserved; move aside before rerun.")); return false; }
    FTavernEditorPreferences Values; Values.bLight=true; Values.FontSize=24; Values.Size=FVector2D(620,410); Values.Position=FVector2D(80,60);
    const bool Saved=FTavernEditorPreferencesStorage::Save(Values,Error,true); TestTrue(TEXT("Separate settings slot saved"),Saved);
    TestTrue(TEXT("Settings read after fresh load"),FTavernEditorPreferencesStorage::Load(Out,Error,true));
    TestTrue(TEXT("All settings roundtrip"),Out.bLight && Out.FontSize==24 && Out.Size.Equals(Values.Size) && Out.Position.Equals(Values.Position));
    Out.Fit(FVector2D(400,340)); TestTrue(TEXT("Restored oversized window clamped"),Out.Position.X+Out.Size.X<=400 && Out.Position.Y+Out.Size.Y<=340);
    if(Saved) TestTrue(TEXT("Only test-created settings slot removed"),UGameplayStatics::DeleteGameInSlot(Slot,0));
    return true;
}
#endif
