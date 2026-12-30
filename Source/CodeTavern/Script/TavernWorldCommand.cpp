#include "TavernWorldCommand.h"

namespace
{
bool ValidIdentifier(const FString& Name)
{
    if (Name.IsEmpty() || Name.Len() > FTavernCommandCatalog::MaxNameLength) return false;
    auto Alpha = [](TCHAR C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') || C == '_'; };
    if (!Alpha(Name[0])) return false;
    for (TCHAR C : Name)
        if (!Alpha(C) && (C < '0' || C > '9')) return false;
    const TCHAR* Reserved[] = {TEXT("if"), TEXT("else"), TEXT("while"), TEXT("for"), TEXT("def"), TEXT("import"),
        TEXT("True"), TEXT("False"), TEXT("None"), TEXT("nan"), TEXT("inf"), TEXT("return"), TEXT("global"),
        TEXT("nonlocal"), TEXT("class"), TEXT("break"), TEXT("continue")};
    for (const TCHAR* Word : Reserved)
        if (Name.Equals(Word, ESearchCase::CaseSensitive)) return false;
    return true;
}

FTavernCommandResult Normalize(FTavernCommandResult Result, bool bCompletion)
{
    const bool bValidStatus = Result.Status == ETavernCommandStatus::Succeeded || Result.Status == ETavernCommandStatus::Failed
        || (!bCompletion && Result.Status == ETavernCommandStatus::Pending);
    if (!bValidStatus || static_cast<uint8>(Result.Code) > static_cast<uint8>(ETavernCommandError::ContractViolation)
        || (Result.Status == ETavernCommandStatus::Failed
        ? Result.Code == ETavernCommandError::None || Result.Message.IsEmpty()
        : Result.Code != ETavernCommandError::None || !Result.Message.IsEmpty()))
        return FTavernCommandResult::Failure(ETavernCommandError::ContractViolation, TEXT("Invalid command provider result."));
    return Result;
}
}

const TCHAR* LexToString(ETavernCommandError Code)
{
    switch (Code)
    {
    case ETavernCommandError::None: return TEXT("None");
    case ETavernCommandError::InvalidArguments: return TEXT("InvalidArguments");
    case ETavernCommandError::Unavailable: return TEXT("Unavailable");
    case ETavernCommandError::Busy: return TEXT("Busy");
    case ETavernCommandError::Rejected: return TEXT("Rejected");
    case ETavernCommandError::Failed: return TEXT("Failed");
    case ETavernCommandError::Cancelled: return TEXT("Cancelled");
    default: return TEXT("ContractViolation");
    }
}

FTavernCommandSignature FTavernCommandCatalog::MoveSignature() { return {TEXT("move"), {TEXT("x"), TEXT("y")}}; }
FTavernCommandCatalog FTavernCommandCatalog::Defaults()
{
    FTavernCommandCatalog Catalog;
    FString Error;
    Catalog.Add(MoveSignature(), Error);
    return Catalog;
}

const FTavernCommandSignature* FTavernCommandCatalog::Find(const FString& Name) const
{
    for (const FTavernCommandSignature& Signature : Signatures)
        if (Signature.Name.Equals(Name, ESearchCase::CaseSensitive)) return &Signature;
    return nullptr;
}

bool FTavernCommandCatalog::Add(const FTavernCommandSignature& Signature, FString& Error)
{
    Error.Reset();
    if (!ValidIdentifier(Signature.Name)) { Error = TEXT("Invalid or reserved command name."); return false; }
    if (Find(Signature.Name)) { Error = TEXT("Duplicate command registration."); return false; }
    if (Signatures.Num() >= MaxCommands) { Error = TEXT("Command registration limit exceeded (64)."); return false; }
    if (Signature.Arguments.Num() > MaxArguments) { Error = TEXT("Command argument limit exceeded (16)."); return false; }
    for (int32 I = 0; I < Signature.Arguments.Num(); ++I)
    {
        if (!ValidIdentifier(Signature.Arguments[I])) { Error = TEXT("Invalid argument name."); return false; }
        for (int32 J = 0; J < I; ++J)
            if (Signature.Arguments[I].Equals(Signature.Arguments[J], ESearchCase::CaseSensitive))
            { Error = TEXT("Duplicate argument name."); return false; }
    }
    Signatures.Add(Signature);
    return true;
}

FTavernCommandResult FTavernCommandResult::Failure(ETavernCommandError Code, const FString& Message)
{
    FTavernCommandResult Result;
    Result.Status = ETavernCommandStatus::Failed;
    Result.Code = Code;
    Result.Message = Message;
    return Result;
}

bool FTavernCommandRegistry::Register(const FTavernCommandSignature& Signature, TSharedPtr<ITavernWorldCommand> Provider, FString& Error)
{
    check(IsInGameThread());
    if (!Provider) { Error = TEXT("Command provider is missing."); return false; }
    if (!Catalog.Add(Signature, Error)) return false;
    Entries.Add({Signature.Name, MoveTemp(Provider)});
    return true;
}

TSharedPtr<ITavernWorldCommand> FTavernCommandRegistry::Find(const FString& Name) const
{
    for (const FEntry& Entry : Entries)
        if (Entry.Name.Equals(Name, ESearchCase::CaseSensitive)) return Entry.Provider;
    return nullptr;
}

struct FTavernCommandDispatcher::FRequest
{
    TSharedPtr<ITavernWorldCommand> Provider;
    FTavernCommandCompletion Completion;
    TOptional<FTavernCommandResult> EarlyResult;
    bool bStarting = true;
    bool bActive = true;
};

FTavernCommandDispatcher::~FTavernCommandDispatcher() { Cancel(); }
bool FTavernCommandDispatcher::IsPending() const { return Active && Active->bActive; }

void FTavernCommandDispatcher::Cancel()
{
    check(IsInGameThread());
    TSharedPtr<FRequest> Request = MoveTemp(Active);
    if (!Request || !Request->bActive) return;
    // Invalidate before provider cancellation, which may synchronously complete.
    Request->bActive = false;
    Request->Completion = nullptr;
    Request->Provider->Cancel();
}

FTavernCommandResult FTavernCommandDispatcher::Begin(const FString& Name, TConstArrayView<double> Arguments,
    FTavernCommandContext Context, FTavernCommandCompletion Completion)
{
    check(IsInGameThread());
    if (IsPending()) return FTavernCommandResult::Failure(ETavernCommandError::Busy, TEXT("A command is already pending."));
    const FTavernCommandSignature* Signature = Registry.GetCatalog().Find(Name);
    TSharedPtr<ITavernWorldCommand> Provider = Registry.Find(Name);
    if (!Signature || !Provider) return FTavernCommandResult::Failure(ETavernCommandError::Unavailable, TEXT("Command is not registered."));
    if (Arguments.Num() != Signature->Arguments.Num())
        return FTavernCommandResult::Failure(ETavernCommandError::InvalidArguments, TEXT("Wrong command argument count."));
    for (double Value : Arguments)
        if (!FMath::IsFinite(Value)) return FTavernCommandResult::Failure(ETavernCommandError::InvalidArguments, TEXT("Command arguments must be finite numbers."));
    TSharedPtr<FRequest> Request = MakeShared<FRequest>();
    Request->Provider = MoveTemp(Provider);
    Request->Completion = MoveTemp(Completion);
    Active = Request;
    Context.Command = Name;
    Context.RequestId = FGuid::NewGuid();
    FTavernCommandResult Result = Request->Provider->Begin(Context, Arguments,
        [Weak = TWeakPtr<FRequest>(Request)](FTavernCommandResult CompletionResult)
        {
            check(IsInGameThread());
            TSharedPtr<FRequest> Pinned = Weak.Pin();
            if (!Pinned || !Pinned->bActive || Pinned->EarlyResult.IsSet()) return;
            CompletionResult = Normalize(MoveTemp(CompletionResult), true);
            if (Pinned->bStarting) { Pinned->EarlyResult = MoveTemp(CompletionResult); return; }
            Pinned->bActive = false;
            FTavernCommandCompletion Callback = MoveTemp(Pinned->Completion);
            if (CompletionResult.Code == ETavernCommandError::ContractViolation) Pinned->Provider->Cancel();
            if (Callback) Callback(MoveTemp(CompletionResult));
        });
    Request->bStarting = false;
    Result = Normalize(MoveTemp(Result), false);
    if (Request->EarlyResult.IsSet() && Result.Status == ETavernCommandStatus::Pending)
        Result = MoveTemp(Request->EarlyResult.GetValue());
    if (Result.Status != ETavernCommandStatus::Pending)
    {
        Request->bActive = false;
        Request->Completion = nullptr;
        // Invalid provider results must not leave an accepted action running.
        if (Result.Code == ETavernCommandError::ContractViolation) Request->Provider->Cancel();
    }
    return Result;
}
