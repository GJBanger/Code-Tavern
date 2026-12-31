#include "TavernProgramLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"

namespace
{
uint32 Integrity(const UTavernProgramSaveGame& Data)
{
    uint32 Crc = FCrc::MemCrc32(&Data.Revision, sizeof(Data.Revision));
    const int32 Count = Data.Programs.Num();
    Crc = FCrc::MemCrc32(&Count, sizeof(Count), Crc);
    for (const auto& Program : Data.Programs)
        for (const FString* Text : { &Program.Name, &Program.Source })
        {
            const int32 Length = Text->Len();
            Crc = FCrc::MemCrc32(&Length, sizeof(Length), Crc);
            Crc = FCrc::MemCrc32(**Text, Length * sizeof(TCHAR), Crc);
        }
    return Crc;
}
class FSaveGameStorage final : public ITavernProgramStorage
{
public:
    explicit FSaveGameStorage(bool bAutomation = false) : bTestSlot(bAutomation) {}
    virtual ETavernProgramRead Read(USaveGame*& Out, FString& Error) override
    {
        Out = nullptr;
        if (!UGameplayStatics::DoesSaveGameExist(Slot(), 0)) return ETavernProgramRead::Missing;
        Out = UGameplayStatics::LoadGameFromSlot(Slot(), 0);
        if (Out) return ETavernProgramRead::Loaded;
        Error = TEXT("Unable to load program SaveGame. Data may be damaged or unreadable; it was not overwritten.");
        return ETavernProgramRead::Failed;
    }
    virtual bool Write(UTavernProgramSaveGame* Data, FString& Error) override
    {
        if (UGameplayStatics::SaveGameToSlot(Data, Slot(), 0)) return true;
        Error = TEXT("SaveGame write failed. The editor draft is still unsaved.");
        return false;
    }
private:
    const TCHAR* Slot() const { return bTestSlot ? TEXT("CodeTavern_SourcePrograms_Automation") : TEXT("CodeTavern_SourcePrograms"); }
    bool bTestSlot = false;
};
}

TSharedRef<ITavernProgramStorage> MakeTavernProgramStorage() { return MakeShared<FSaveGameStorage>(); }
#if WITH_DEV_AUTOMATION_TESTS
TSharedRef<ITavernProgramStorage> MakeTavernAutomationProgramStorage() { return MakeShared<FSaveGameStorage>(true); }
const TCHAR* TavernAutomationProgramSlot() { return TEXT("CodeTavern_SourcePrograms_Automation"); }
#endif

bool UTavernProgramLibrary::ValidateName(const FString& Name, FString& Error)
{
    Error.Reset();
    if (Name.IsEmpty() || Name.Len() > MaxNameLength || !Name.Equals(Name.TrimStartAndEnd(), ESearchCase::CaseSensitive))
    { Error = TEXT("Program name must contain 1-48 characters without leading or trailing spaces."); return false; }
    for (TCHAR C : Name)
        if (!FChar::IsAlnum(C) && C != ' ' && C != '_' && C != '-')
        { Error = TEXT("Use letters, digits, spaces, '_' or '-' in a program name. Paths and control characters are not allowed."); return false; }
    return true;
}

bool UTavernProgramLibrary::ValidateSource(const FString& Source, FString& Error)
{
    Error.Reset();
    if (Source.Len() > MaxSourceLength) { Error = TEXT("Source exceeds 65536 characters."); return false; }
    for (TCHAR C : Source)
        if (C == 0) { Error = TEXT("Source contains an embedded NUL character."); return false; }
    return true;
}

void UTavernProgramLibrary::SetStorage(TSharedRef<ITavernProgramStorage> InStorage)
{
    Storage = InStorage; Programs.Reset(); Revision = 0; State = ETavernLibraryState::Unloaded;
}

bool UTavernProgramLibrary::Validate(const UTavernProgramSaveGame& Data, FString& Error) const
{
    if (Data.Revision < 0 || Data.Programs.Num() > MaxPrograms) { Error = TEXT("Invalid program library size or revision."); return false; }
    int32 Total = 0;
    for (int32 I = 0; I < Data.Programs.Num(); ++I)
    {
        const FTavernSavedProgram& Program = Data.Programs[I];
        if (!ValidateName(Program.Name, Error) || !ValidateSource(Program.Source, Error)) return false;
        Total += Program.Source.Len();
        if (Total > MaxTotalSourceLength) { Error = TEXT("Library source limit exceeded (262144 characters)."); return false; }
        for (int32 J = 0; J < I; ++J)
            if (Program.Name.Equals(Data.Programs[J].Name, ESearchCase::IgnoreCase))
            { Error = TEXT("Duplicate program names in SaveGame."); return false; }
    }
    if (Data.Integrity != Integrity(Data)) { Error = TEXT("Program SaveGame integrity check failed. Original data was not overwritten."); return false; }
    return true;
}

bool UTavernProgramLibrary::Reload(FString& Error)
{
    check(IsInGameThread());
    Error.Reset(); Programs.Reset(); Revision = 0;
    if (!Storage) Storage = MakeTavernProgramStorage();
    USaveGame* Raw = nullptr;
    const ETavernProgramRead Read = Storage->Read(Raw, Error);
    if (Read == ETavernProgramRead::Missing) { State = ETavernLibraryState::Missing; return true; }
    if (Read != ETavernProgramRead::Loaded || !Raw) { State = ETavernLibraryState::Corrupt; return false; }
    UTavernProgramSaveGame* Data = Cast<UTavernProgramSaveGame>(Raw);
    if (!Data || !Data->FormatId.Equals(TEXT("CodeTavern.SourcePrograms"), ESearchCase::CaseSensitive) || Data->FormatVersion != 1)
    { State = ETavernLibraryState::Incompatible; Error = TEXT("Incompatible program SaveGame format/version. Saving is disabled; original data is preserved."); return false; }
    if (!Validate(*Data, Error)) { State = ETavernLibraryState::Corrupt; return false; }
    Programs = Data->Programs; Revision = Data->Revision; State = ETavernLibraryState::Ready;
    return true;
}

const FTavernSavedProgram* UTavernProgramLibrary::Find(const FString& Name) const
{
    for (const FTavernSavedProgram& Program : Programs)
        if (Program.Name.Equals(Name, ESearchCase::IgnoreCase)) return &Program;
    return nullptr;
}

TArray<FString> UTavernProgramLibrary::GetNames() const
{
    TArray<FString> Names;
    for (const FTavernSavedProgram& Program : Programs) Names.Add(Program.Name);
    Names.Sort([](const FString& A, const FString& B) { return A.Compare(B, ESearchCase::IgnoreCase) < 0; });
    return Names;
}

bool UTavernProgramLibrary::SaveProgram(const FString& Name, const FString& Source, bool bOverwriteConfirmed,
    int32 ExpectedRevision, FString& Error)
{
    check(IsInGameThread());
    if (!ValidateName(Name, Error) || !ValidateSource(Source, Error)) return false;
    if (!Reload(Error)) return false;
    if (Revision != ExpectedRevision) { Error = TEXT("Program library changed. Review the list and press Save again."); return false; }
    const FTavernSavedProgram* Existing = Find(Name);
    if (Existing && !bOverwriteConfirmed) { Error = TEXT("Overwrite confirmation is required."); return false; }
    if (!Existing && Programs.Num() >= MaxPrograms) { Error = TEXT("Program limit reached (32)."); return false; }
    if (Revision == MAX_int32) { Error = TEXT("Program library revision limit reached."); return false; }
    UTavernProgramSaveGame* Candidate = NewObject<UTavernProgramSaveGame>();
    Candidate->FormatId = TEXT("CodeTavern.SourcePrograms"); Candidate->FormatVersion = 1;
    Candidate->Revision = Revision + 1; Candidate->Programs = Programs;
    bool bReplaced = false;
    for (FTavernSavedProgram& Program : Candidate->Programs)
        if (Program.Name.Equals(Name, ESearchCase::IgnoreCase))
        { Program.Name = Name; Program.Source = Source; bReplaced = true; break; }
    if (!bReplaced)
    {
        FTavernSavedProgram Program; Program.Name = Name; Program.Source = Source;
        Candidate->Programs.Add(MoveTemp(Program));
    }
    Candidate->Integrity = Integrity(*Candidate);
    if (!Validate(*Candidate, Error) || !Storage->Write(Candidate, Error)) return false;
    Programs = Candidate->Programs; Revision = Candidate->Revision; State = ETavernLibraryState::Ready;
    return true;
}
