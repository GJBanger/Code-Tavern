#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "TavernProgramSaveGame.h"
#include "TavernProgramLibrary.generated.h"

enum class ETavernProgramRead : uint8 { Missing, Loaded, Failed };
enum class ETavernLibraryState : uint8 { Unloaded, Ready, Missing, Corrupt, Incompatible };

/** Small injection seam for failure tests; production has exactly one fixed SaveGame slot. */
class ITavernProgramStorage
{
public:
    virtual ~ITavernProgramStorage() = default;
    virtual ETavernProgramRead Read(USaveGame*& Out, FString& Error) = 0;
    virtual bool Write(UTavernProgramSaveGame* Data, FString& Error) = 0;
};

CODETAVERN_API TSharedRef<ITavernProgramStorage> MakeTavernProgramStorage();
#if WITH_DEV_AUTOMATION_TESTS
CODETAVERN_API TSharedRef<ITavernProgramStorage> MakeTavernAutomationProgramStorage();
CODETAVERN_API const TCHAR* TavernAutomationProgramSlot();
#endif

UCLASS()
class CODETAVERN_API UTavernProgramLibrary : public UObject
{
    GENERATED_BODY()
public:
    static constexpr int32 MaxPrograms = 32;
    static constexpr int32 MaxNameLength = 48;
    static constexpr int32 MaxSourceLength = 65536;
    static constexpr int32 MaxTotalSourceLength = 262144;
    static bool ValidateName(const FString& Name, FString& Error);
    static bool ValidateSource(const FString& Source, FString& Error);

    // Must be injected before use; never accepts a filesystem path or player-supplied slot name.
    void SetStorage(TSharedRef<ITavernProgramStorage> InStorage);
    bool Reload(FString& Error);
    bool SaveProgram(const FString& Name, const FString& Source, bool bOverwriteConfirmed, int32 ExpectedRevision, FString& Error);
    const FTavernSavedProgram* Find(const FString& Name) const;
    TArray<FString> GetNames() const;
    ETavernLibraryState GetState() const { return State; }
    bool IsWritable() const { return State == ETavernLibraryState::Ready || State == ETavernLibraryState::Missing; }
    int32 GetRevision() const { return Revision; }
private:
    bool Validate(const UTavernProgramSaveGame& Data, FString& Error) const;
    TSharedPtr<ITavernProgramStorage> Storage;
    TArray<FTavernSavedProgram> Programs;
    int32 Revision = 0;
    ETavernLibraryState State = ETavernLibraryState::Unloaded;
};
