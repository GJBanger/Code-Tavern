#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Current language contract: finite positional numbers, action-only (no returned script value). */
struct FTavernCommandSignature
{
    FString Name;
    TArray<FString> Arguments;
};

/** Syntax-only snapshot. No UObject access, handler calls, or world side effects. */
class CODETAVERN_API FTavernCommandCatalog
{
public:
    static constexpr int32 MaxCommands = 64;
    static constexpr int32 MaxArguments = 16;
    static constexpr int32 MaxNameLength = 64;
    static FTavernCommandCatalog Defaults();
    static FTavernCommandSignature MoveSignature();
    bool Add(const FTavernCommandSignature& Signature, FString& Error);
    const FTavernCommandSignature* Find(const FString& Name) const;
private:
    TArray<FTavernCommandSignature> Signatures;
};

enum class ETavernCommandStatus : uint8 { Succeeded, Pending, Failed };
enum class ETavernCommandError : uint8
{
    None, InvalidArguments, Unavailable, Busy, Rejected, Failed, Cancelled, ContractViolation
};
CODETAVERN_API const TCHAR* LexToString(ETavernCommandError Code);

struct CODETAVERN_API FTavernCommandResult
{
    ETavernCommandStatus Status = ETavernCommandStatus::Succeeded;
    ETavernCommandError Code = ETavernCommandError::None;
    FString Message;
    static FTavernCommandResult Success() { return {}; }
    static FTavernCommandResult Pending() { FTavernCommandResult R; R.Status = ETavernCommandStatus::Pending; return R; }
    static FTavernCommandResult Failure(ETavernCommandError Code, const FString& Message);
};

struct FTavernCommandContext
{
    TWeakObjectPtr<UObject> Target;
    TWeakObjectPtr<UWorld> World;
    FString Command;
    int32 SourceLine = 1;
    double FloorZ = 0;
    FGuid RequestId;
};

using FTavernCommandCompletion = TFunction<void(FTavernCommandResult)>;

/** One provider instance per script executor. All methods/completions run on the game thread.
 * Pending completes once with Success/Failure. Immediate results do not call Completion.
 * Cancel is idempotent, cancels only this provider's accepted action and disconnects its events.
 * Never retain argument views/context references; copy needed data. No blocking waits. */
class CODETAVERN_API ITavernWorldCommand
{
public:
    virtual ~ITavernWorldCommand() = default;
    virtual FTavernCommandResult Begin(const FTavernCommandContext& Context, TConstArrayView<double> Arguments,
        FTavernCommandCompletion Completion) = 0;
    virtual void Cancel() = 0;
};

class CODETAVERN_API FTavernCommandRegistry
{
public:
    bool Register(const FTavernCommandSignature& Signature, TSharedPtr<ITavernWorldCommand> Provider, FString& Error);
    const FTavernCommandCatalog& GetCatalog() const { return Catalog; }
    TSharedPtr<ITavernWorldCommand> Find(const FString& Name) const;
private:
    struct FEntry { FString Name; TSharedPtr<ITavernWorldCommand> Provider; };
    FTavernCommandCatalog Catalog;
    TArray<FEntry> Entries;
};

/** Single-flight dispatcher. Every invocation gets its own invalidatable completion gate.
 * Late/duplicate completions cannot affect a later invocation, including after Stop/Reset. */
class CODETAVERN_API FTavernCommandDispatcher
{
public:
    explicit FTavernCommandDispatcher(const FTavernCommandRegistry& InRegistry) : Registry(InRegistry) {}
    ~FTavernCommandDispatcher();
    FTavernCommandDispatcher(const FTavernCommandDispatcher&) = delete;
    FTavernCommandDispatcher& operator=(const FTavernCommandDispatcher&) = delete;
    FTavernCommandResult Begin(const FString& Name, TConstArrayView<double> Arguments,
        FTavernCommandContext Context, FTavernCommandCompletion Completion);
    void Cancel();
    bool IsPending() const;
private:
    struct FRequest;
    const FTavernCommandRegistry& Registry;
    TSharedPtr<FRequest> Active;
};
