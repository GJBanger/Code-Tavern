#include "TavernCodeEditorSession.h"
#include "TavernCodeEditorWidget.h"
#include "../Script/TavernScriptTestRobot.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableTextBox.h"
#include "Components/MultiLineEditableTextBox.h"
#include "UObject/StrongObjectPtr.h"

namespace TavernProgramsTests
{
class FMemoryStorage : public ITavernProgramStorage
{
public:
    TArray<uint8> Bytes;
    bool bFailRead = false, bFailWrite = false;
    int32 Writes = 0;
    ETavernProgramRead Read(USaveGame*& Out, FString& Error) override
    {
        Out = nullptr;
        if (bFailRead) { Error = TEXT("Injected damaged SaveGame"); return ETavernProgramRead::Failed; }
        if (Bytes.IsEmpty()) return ETavernProgramRead::Missing;
        Out = UGameplayStatics::LoadGameFromMemory(Bytes);
        return Out ? ETavernProgramRead::Loaded : ETavernProgramRead::Failed;
    }
    bool Write(UTavernProgramSaveGame* Data, FString& Error) override
    {
        if (bFailWrite) { Error = TEXT("Injected write failure"); return false; }
        ++Writes;
        return UGameplayStatics::SaveGameToMemory(Data, Bytes);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernProgramsStorage, "CodeTavern.UI.Programs.Storage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernProgramsStorage::RunTest(const FString& Parameters)
{
    using namespace TavernProgramsTests;
    auto Storage = MakeShared<FMemoryStorage>();
    TStrongObjectPtr<UTavernProgramLibrary> Lib(NewObject<UTavernProgramLibrary>());
    Lib->SetStorage(Storage);
    FString Error;
    TestTrue(TEXT("Missing is empty and valid"), Lib->Reload(Error));
    TestEqual(TEXT("Read does not autosave"), Storage->Writes, 0);
    const FString Source = TEXT("def route(x):\r\n    if x > 0:\r\n        move(x, 0)  \r\n\r\nroute(200)\n");
    TestTrue(TEXT("Create and save"), Lib->SaveProgram(TEXT("Route 1"), Source, false, 0, Error));
    TestTrue(TEXT("Second program"), Lib->SaveProgram(TEXT("Second"), TEXT("X=1\n"), false, 1, Error));
    TestFalse(TEXT("Case-insensitive overwrite requires confirmation"), Lib->SaveProgram(TEXT("route 1"), TEXT("changed"), false, 2, Error));
    TestEqual(TEXT("Rejected save did not write"), Storage->Writes, 2);
    TStrongObjectPtr<UTavernProgramLibrary> Fresh(NewObject<UTavernProgramLibrary>());
    Fresh->SetStorage(Storage);
    TestTrue(TEXT("Deserialize in new library"), Fresh->Reload(Error));
    TestEqual(TEXT("Multiple programs"), Fresh->GetNames().Num(), 2);
    const FTavernSavedProgram* Program = Fresh->Find(TEXT("Route 1"));
    TestTrue(TEXT("Exact CRLF LF trailing spaces and indentation"), Program && Program->Source.Equals(Source, ESearchCase::CaseSensitive));
    TestTrue(TEXT("Confirmed overwrite"), Fresh->SaveProgram(TEXT("Route 1"), TEXT("x=2"), true, 2, Error));
    TestFalse(TEXT("Stale revision rejected"), Lib->SaveProgram(TEXT("Third"), TEXT(""), false, 2, Error));
    for (const TCHAR* Name : {TEXT(""), TEXT(" leading"), TEXT("trailing "), TEXT("../file"), TEXT("a/b"), TEXT("a\\b"), TEXT("a:b"), TEXT("a\nb")})
        TestFalse(FString::Printf(TEXT("Invalid name %s"), Name), UTavernProgramLibrary::ValidateName(Name, Error));
    TestFalse(TEXT("Name limit"), UTavernProgramLibrary::ValidateName(FString::ChrN(49, 'a'), Error));
    TestFalse(TEXT("Source limit"), Lib->SaveProgram(TEXT("Huge"), FString::ChrN(65537, 'a'), false, Lib->GetRevision(), Error));
    Storage->bFailWrite = true;
    TestFalse(TEXT("Write failure reported"), Lib->SaveProgram(TEXT("Third"), TEXT("draft"), false, Lib->GetRevision(), Error));
    TestTrue(TEXT("Write failure leaves old records"), Lib->Find(TEXT("Route 1")) != nullptr && Lib->Find(TEXT("Third")) == nullptr);
    Storage->bFailWrite = false; Storage->bFailRead = true;
    TestFalse(TEXT("Damaged bytes read rejected"), Lib->Reload(Error));
    TestTrue(TEXT("Clean state after failed read"), Lib->GetNames().IsEmpty() && !Lib->IsWritable());
    TestFalse(TEXT("Damaged data cannot be overwritten"), Lib->SaveProgram(TEXT("New"), TEXT(""), false, 0, Error));
    Storage->bFailRead = false;
    TestTrue(TEXT("Recover by reading valid data"), Lib->Reload(Error));
    USaveGame* Raw = nullptr; Storage->Read(Raw, Error);
    auto Tampered = Cast<UTavernProgramSaveGame>(Raw);
    if (TestNotNull(TEXT("Valid serialized class"), Tampered))
    {
        Tampered->Programs[0].Source = TEXT("corrupted payload"); Storage->Write(Tampered, Error);
        TestFalse(TEXT("Changed payload rejected by integrity check"), Lib->Reload(Error));
        TestTrue(TEXT("Integrity diagnostic"), Error.Contains(TEXT("integrity")));
    }
    auto Invalid = NewObject<UTavernProgramSaveGame>();
    Invalid->FormatId = TEXT("CodeTavern.SourcePrograms");
    Invalid->FormatVersion = 99;
    Storage->Write(Invalid, Error);
    TestFalse(TEXT("Incompatible version"), Lib->Reload(Error));
    Invalid->FormatVersion = 1;
    FTavernSavedProgram Record; Record.Name = TEXT("A"); Record.Source = TEXT("a=1");
    Invalid->Programs.Add(Record); Record.Name = TEXT("a"); Invalid->Programs.Add(Record);
    Storage->Write(Invalid, Error);
    TestFalse(TEXT("Duplicate names corrupt"), Lib->Reload(Error));
    TestTrue(TEXT("Duplicate diagnostic"), Error.Contains(TEXT("Duplicate")));
    Invalid->Programs.Reset();
    for (int32 I=0; I<33; ++I) { Record.Name = FString::Printf(TEXT("P%d"), I); Invalid->Programs.Add(Record); }
    Storage->Write(Invalid, Error);
    TestFalse(TEXT("Program count limit"), Lib->Reload(Error));
    TestTrue(TEXT("Count diagnostic"), Error.Contains(TEXT("size")));
    Invalid->Programs.SetNum(5);
    for (auto& R : Invalid->Programs) R.Source = FString::ChrN(65536, ' ');
    Storage->Write(Invalid, Error);
    TestFalse(TEXT("Aggregate source limit"), Lib->Reload(Error));
    TestTrue(TEXT("Aggregate diagnostic"), Error.Contains(TEXT("limit")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernProgramsSession, "CodeTavern.UI.Programs.Session",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernProgramsSession::RunTest(const FString& Parameters)
{
    using namespace TavernProgramsTests;
    auto Storage = MakeShared<FMemoryStorage>();
    TStrongObjectPtr<UTavernProgramLibrary> Lib(NewObject<UTavernProgramLibrary>());
    Lib->SetStorage(Storage);
    TStrongObjectPtr<UTavernCodeEditorSession> Session(NewObject<UTavernCodeEditorSession>());
    Session->UseProgramLibrary(Lib.Get());
    Session->UpdateDraft(TEXT("First"), TEXT("move(200,0)"));
    TestTrue(TEXT("Dirty draft"), Session->GetProgramView().bDirty);
    TestTrue(TEXT("Explicit save"), Session->RequestSave());
    TestFalse(TEXT("Saved clean"), Session->GetProgramView().bDirty);
    Session->UpdateDraft(TEXT("First"), TEXT("move(400,0)"));
    TestFalse(TEXT("Overwrite asks"), Session->RequestSave());
    TestTrue(TEXT("Pending"), Session->GetProgramView().bPending);
    Session->CancelProgramAction();
    TestTrue(TEXT("Cancel keeps stored source"), Lib->Find(TEXT("First"))->Source.Equals(TEXT("move(200,0)"), ESearchCase::CaseSensitive));
    Session->RequestSave(); TestTrue(TEXT("Confirm overwrite"), Session->ConfirmProgramAction());
    Session->UpdateDraft(TEXT("First"), TEXT("move(600,0)"));
    TestFalse(TEXT("New asks about unsaved"), Session->RequestNew());
    Session->CancelProgramAction();
    TestTrue(TEXT("Cancel retains draft"), Session->GetDraftSource().Contains(TEXT("600")));
    Session->RequestLoad(TEXT("First"));
    TestTrue(TEXT("Load asks about unsaved"), Session->GetProgramView().bPending);
    TestTrue(TEXT("Confirm loads exact saved source"), Session->ConfirmProgramAction());
    TestTrue(TEXT("Loaded original"), Session->GetDraftSource().Contains(TEXT("400")));
    Session->UpdateDraft(TEXT("First"), TEXT("draft")); Session->RequestSave();
    Session->UpdateDraft(TEXT("First"), TEXT("changed after prompt"));
    TestFalse(TEXT("Stale confirmation cannot save"), Session->ConfirmProgramAction());
    Session->RequestNew(); TestTrue(TEXT("Confirmed New"), Session->ConfirmProgramAction());
    TestTrue(TEXT("New empty"), Session->GetDraftSource().IsEmpty());
    TestEqual(TEXT("New and editing never autosave"), Storage->Writes, 2);
    Session->RequestLoad(TEXT("First"));
    Session->UpdateDraft(TEXT("First"), TEXT("keep this draft"));
    Session->RequestLoad(TEXT("First")); Storage->bFailRead = true;
    TestFalse(TEXT("Load failure reported"), Session->ConfirmProgramAction());
    TestTrue(TEXT("Failed load keeps draft and clears pending/list"), Session->GetDraftSource().Contains(TEXT("keep this"))
        && !Session->GetProgramView().bPending && Session->GetProgramView().Names.IsEmpty());
    Storage->bFailRead = false; Session->ReloadPrograms();
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
    if (!TestNotNull(TEXT("World owner"), Owner)) return false;
    auto Script = NewObject<UTavernScriptComponent>(Owner); Script->RegisterComponent();
    TStrongObjectPtr<UTavernScriptTestRobot> Robot(NewObject<UTavernScriptTestRobot>());
    Session->BindInterpreter(Script, Robot.Get());
    TestTrue(TEXT("Existing Run"), Session->RunSource(TEXT("move(200,0)\nmove(400,0)")));
    Script->TickComponent(.016f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Running New rejected"), Session->RequestNew());
    TestFalse(TEXT("Running Load rejected"), Session->RequestLoad(TEXT("First")));
    TestFalse(TEXT("Running draft replacement rejected"), Session->UpdateDraft(TEXT("Other"), TEXT("")));
    TestFalse(TEXT("Running Save rejected"), Session->RequestSave());
    Session->Stop(); Robot->Finish(ERobotMoveOutcome::Reached);
    TestTrue(TEXT("Stop survives late event"), Script->GetScriptResult().State == ETavernScriptState::Stopped);
    TestEqual(TEXT("No second move after Stop"), Robot->Targets.Num(), 1);
    TestTrue(TEXT("Run after Stop"), Session->RunSource(TEXT("")));
    TestTrue(TEXT("Empty program completes"), Script->GetScriptResult().State == ETavernScriptState::Completed);
    Script->DestroyComponent(); World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernProgramsSlot, "CodeTavern.UI.Programs.SaveGameRoundTrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernProgramsSlot::RunTest(const FString& Parameters)
{
    const TCHAR* Slot = TavernAutomationProgramSlot();
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    { AddError(TEXT("Reserved automation slot already exists; preserved without overwrite. Move it aside before rerunning.")); return false; }
    FString Error;
    TStrongObjectPtr<UTavernProgramLibrary> A(NewObject<UTavernProgramLibrary>());
    A->SetStorage(MakeTavernAutomationProgramStorage()); A->Reload(Error);
    const bool bSaved = A->SaveProgram(TEXT("RoundTrip"), TEXT("x=1\r\n    move(x,0)  \n"), false, 0, Error);
    TestTrue(TEXT("Actual UE SaveGameToSlot"), bSaved);
    TStrongObjectPtr<UTavernProgramLibrary> B(NewObject<UTavernProgramLibrary>());
    B->SetStorage(MakeTavernAutomationProgramStorage());
    TestTrue(TEXT("New instance loads disk slot"), B->Reload(Error));
    const auto* P = B->Find(TEXT("RoundTrip"));
    TestTrue(TEXT("Exact disk roundtrip"), P && P->Source.Equals(TEXT("x=1\r\n    move(x,0)  \n"), ESearchCase::CaseSensitive));
    if (bSaved) TestTrue(TEXT("Remove only test-created slot"), UGameplayStatics::DeleteGameInSlot(Slot, 0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTavernProgramsWidget, "CodeTavern.UI.Programs.Widget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FTavernProgramsWidget::RunTest(const FString& Parameters)
{
    using namespace TavernProgramsTests;
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("World"), World)) return false;
    TStrongObjectPtr<UTavernCodeEditorWidget> Widget(CreateWidget<UTavernCodeEditorWidget>(World));
    TSharedPtr<SWidget> Slate = Widget->TakeWidget();
    auto Storage = MakeShared<FMemoryStorage>();
    TStrongObjectPtr<UTavernProgramLibrary> Lib(NewObject<UTavernProgramLibrary>());
    Lib->SetStorage(Storage); Widget->GetEditorSession()->UseProgramLibrary(Lib.Get()); Widget->RefreshEditorView();
    auto Name = Cast<UEditableTextBox>(Widget->GetWidgetFromName(TEXT("ProgramNameInput")));
    auto Code = Cast<UMultiLineEditableTextBox>(Widget->GetWidgetFromName(TEXT("CodeInput")));
    auto List = Cast<UComboBoxString>(Widget->GetWidgetFromName(TEXT("ProgramList")));
    auto Click = [&](const TCHAR* ButtonName)
    {
        auto Button = Cast<UButton>(Widget->GetWidgetFromName(ButtonName));
        if (TestNotNull(ButtonName, Button)) Button->OnClicked.Broadcast();
    };
    if (TestNotNull(TEXT("Name input"), Name) && TestNotNull(TEXT("Source input"), Code) && TestNotNull(TEXT("Program selector"), List))
    {
        const FString Source = TEXT("x=200\nif x>0:\n    move(x, 0)  \n");
        Name->SetText(FText::FromString(TEXT("Widget program"))); Code->SetText(FText::FromString(Source));
        TestEqual(TEXT("Editing no autosave"), Storage->Writes, 0);
        Click(TEXT("SaveButton"));
        TestEqual(TEXT("Save through native button"), Storage->Writes, 1);
        Code->SetText(FText::FromString(TEXT("changed"))); Click(TEXT("SaveButton"));
        TestTrue(TEXT("Overwrite UI prompt visible"), Widget->GetWidgetFromName(TEXT("ConfirmationText"))->IsVisible());
        Click(TEXT("CancelButton")); TestEqual(TEXT("Cancel no write"), Storage->Writes, 1);
        Click(TEXT("NewButton")); Click(TEXT("ConfirmButton"));
        TestTrue(TEXT("New clears CodeInput"), Code->GetText().IsEmpty());
        List->SetSelectedOption(TEXT("Widget program"));
        TestTrue(TEXT("Selection loads into CodeInput exactly"), Code->GetText().ToString().Equals(Source, ESearchCase::CaseSensitive));
        Code->SetText(FText::FromString(TEXT("unsaved"))); Click(TEXT("LoadButton")); Click(TEXT("ConfirmButton"));
        TestTrue(TEXT("Load confirmation restores original"), Code->GetText().ToString().Equals(Source, ESearchCase::CaseSensitive));
        TestEqual(TEXT("Load/New no hidden writes"), Storage->Writes, 1);
    }
    Widget->ReleaseSlateResources(true); Slate.Reset(); Widget.Reset(); World->DestroyWorld(false);
    return true;
}
#endif
