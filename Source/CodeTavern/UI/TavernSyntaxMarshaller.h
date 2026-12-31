#pragma once

#include "CoreMinimal.h"
#include "Framework/Text/PlainTextLayoutMarshaller.h"
#include "../Script/TavernWorldCommand.h"

enum class ETavernSyntaxColor : uint8 { Text, Keyword, Number, Builtin, Function, Operator };
struct FTavernSyntaxSpan
{
    int32 Begin = 0, End = 0;
    ETavernSyntaxColor Color = ETavernSyntaxColor::Text;
};

/** Presentation lexer only: never compiles, validates, executes, or rewrites player code. */
class FTavernSyntaxMarshaller : public FPlainTextLayoutMarshaller
{
public:
    static constexpr int32 MaxSource = 65536;
    static constexpr int32 MaxLines = 4096;
    static constexpr int32 MaxSpansPerLine = 512;
    static constexpr int32 MaxRuns = 8192;
    FTavernSyntaxMarshaller() : Commands(FTavernCommandCatalog::Defaults()) {}
    virtual bool RequiresLiveUpdate() const override { return true; }
    virtual void SetText(const FString& Source, FTextLayout& Layout) override;
    static TArray<FTavernSyntaxSpan> Tokenize(const FString& Line, const FTavernCommandCatalog& Commands);
    static FLinearColor Color(ETavernSyntaxColor Kind, bool bLight = false);
    void SetLight(bool Value) { if (bLight != Value) { bLight = Value; MakeDirty(); } }
    static const TCHAR* Name(ETavernSyntaxColor Kind);
    int32 GetRetokenizedLines() const { return RetokenizedLines; }
    bool IsPlainFallback() const { return bPlainFallback; }
    // Native integration seam for future catalog snapshots; does not register new script commands.
    void SetCommands(const FTavernCommandCatalog& Catalog) { Commands = Catalog; Cache.Reset(); MakeDirty(); }
private:
    struct FLine { FString Text; TArray<FTavernSyntaxSpan> Spans; };
    FTavernCommandCatalog Commands;
    TArray<FLine> Cache;
    int32 RetokenizedLines = 0;
    bool bPlainFallback = false;
    bool bLight = false;
};
