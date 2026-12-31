#include "TavernEditorPreferences.h"
#include "Kismet/GameplayStatics.h"

namespace { FLinearColor C(const TCHAR* S) { return FLinearColor::FromSRGBColor(FColor::FromHex(S)); } }
bool FTavernEditorPreferences::IsValid() const
{
    return FontSize >= 12 && FontSize <= 24 && FMath::IsFinite(Position.X) && FMath::IsFinite(Position.Y)
        && FMath::IsFinite(Size.X) && FMath::IsFinite(Size.Y) && Position.X >= 0 && Position.Y >= 0
        && Position.X <= 100000 && Position.Y <= 100000 && Size.X > 0 && Size.Y > 0 && Size.X <= 100000 && Size.Y <= 100000;
}
void FTavernEditorPreferences::Fit(FVector2D Viewport, float DPI)
{
    if (!IsValid()) *this = FTavernEditorPreferences();
    if (!FMath::IsFinite(Viewport.X) || !FMath::IsFinite(Viewport.Y) || Viewport.X <= 0 || Viewport.Y <= 0) return;
    DPI = FMath::IsFinite(DPI) && DPI > 0 ? DPI : 1;
    Size.X = FMath::Clamp(Size.X, FMath::Min(FMath::Max(360.,360. / DPI), Viewport.X), Viewport.X);
    Size.Y = FMath::Clamp(Size.Y, FMath::Min(FMath::Max(320.,320. / DPI), Viewport.Y), Viewport.Y);
    Position.X = FMath::Clamp(Position.X, 0., FMath::Max(0., Viewport.X - Size.X));
    Position.Y = FMath::Clamp(Position.Y, 0., FMath::Max(0., Viewport.Y - Size.Y));
}
const TCHAR* FTavernEditorPreferencesStorage::Slot(bool bAutomation)
{ return bAutomation ? TEXT("CodeTavern_EditorPreferences_Automation") : TEXT("CodeTavern_EditorPreferences"); }
bool FTavernEditorPreferencesStorage::Decode(USaveGame* Raw, FTavernEditorPreferences& Out, FString& Error)
{
    Out = FTavernEditorPreferences();
    auto* Data = Cast<UTavernEditorPreferencesSave>(Raw);
    if (!Data || Data->Version != 1 || !Data->Kind.Equals(TEXT("CodeTavern.EditorPreferences"), ESearchCase::CaseSensitive) || !Data->Values.IsValid())
    { Error = TEXT("Editor settings damaged or incompatible; defaults used. Source programs are unchanged."); return false; }
    Out = Data->Values; Error.Reset(); return true;
}
bool FTavernEditorPreferencesStorage::Load(FTavernEditorPreferences& Out, FString& Error, bool bAutomation)
{
    Out = FTavernEditorPreferences(); Error.Reset();
    if (!UGameplayStatics::DoesSaveGameExist(Slot(bAutomation),0)) return true;
    return Decode(UGameplayStatics::LoadGameFromSlot(Slot(bAutomation),0),Out,Error);
}
bool FTavernEditorPreferencesStorage::Save(const FTavernEditorPreferences& Values, FString& Error, bool bAutomation)
{
    if (!Values.IsValid()) { Error = TEXT("Invalid editor settings were not saved."); return false; }
    auto* Data = NewObject<UTavernEditorPreferencesSave>();
    Data->Kind = TEXT("CodeTavern.EditorPreferences"); Data->Version = 1; Data->Values = Values;
    if (!UGameplayStatics::SaveGameToSlot(Data,Slot(bAutomation),0)) { Error = TEXT("Unable to save editor settings."); return false; }
    Error.Reset(); return true;
}
FTavernEditorPalette FTavernEditorPalette::Get(bool Light)
{
    return Light ? FTavernEditorPalette{C(TEXT("F1F5F9")),C(TEXT("FFFFFF")),C(TEXT("172033")),C(TEXT("475569")),
        C(TEXT("E2E8F0")),C(TEXT("CBD5E1")),C(TEXT("64748B")),C(TEXT("991B1B")),C(TEXT("854D0E")),C(TEXT("166534")),C(TEXT("BFDBFE"))}
        : FTavernEditorPalette{C(TEXT("151C27")),C(TEXT("0B111A")),C(TEXT("E6EDF7")),C(TEXT("94A3B8")),
        C(TEXT("2A3547")),C(TEXT("3A485D")),C(TEXT("475569")),C(TEXT("FFB4A9")),C(TEXT("F4C36B")),C(TEXT("75D7B0")),C(TEXT("334C70"))};
}
