#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "TavernEditorPreferences.generated.h"

USTRUCT()
struct FTavernEditorPreferences
{
    GENERATED_BODY()
    UPROPERTY(SaveGame) bool bLight = false;
    UPROPERTY(SaveGame) int32 FontSize = 16;
    UPROPERTY(SaveGame) FVector2D Position = FVector2D(20,20);
    UPROPERTY(SaveGame) FVector2D Size = FVector2D(496,680);
    bool IsValid() const;
    // Viewport and values are in the same UMG local coordinate space; DPI is physical pixels per local unit.
    void Fit(FVector2D Viewport, float DPI = 1.f);
};

UCLASS()
class UTavernEditorPreferencesSave : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY(SaveGame) int32 Version = 0;
    UPROPERTY(SaveGame) FString Kind;
    UPROPERTY(SaveGame) FTavernEditorPreferences Values;
};

class FTavernEditorPreferencesStorage
{
public:
    static const TCHAR* Slot(bool bAutomation = false);
    static bool Load(FTavernEditorPreferences& Out, FString& Error, bool bAutomation = false);
    static bool Save(const FTavernEditorPreferences& Values, FString& Error, bool bAutomation = false);
    static bool Decode(USaveGame* Data, FTavernEditorPreferences& Out, FString& Error);
};

struct FTavernEditorPalette
{
    FLinearColor Panel, Input, Text, Muted, Button, Hover, Border, Error, Warning, Success, Selection;
    static FTavernEditorPalette Get(bool bLight);
};
