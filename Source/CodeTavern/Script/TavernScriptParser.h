#pragma once

#include "CoreMinimal.h"
#include "TavernScriptExpression.h"
#include "TavernWorldCommand.h"

// Keep syntax and instructions independent of actors and navigation.
enum class ETavernOpcode : uint8 { Command, Assign, JumpIfFalse, Jump, Call, FunctionEnter, FunctionExit };

struct FTavernInstruction
{
    ETavernOpcode Opcode = ETavernOpcode::Command;
    FTavernExpression X;
    FTavernExpression Y;
    FString Variable;
    int32 Line = 1;
    int32 JumpTarget = INDEX_NONE;
    int32 FunctionIndex = INDEX_NONE;
    TArray<FTavernExpression> Arguments;
};

struct FTavernFunction
{
    FString Name;
    TArray<FString> Parameters;
    int32 Entry = INDEX_NONE;
    int32 Exit = INDEX_NONE;
    int32 Line = 1;
};

struct FTavernParseError
{
    int32 Line = 0;
    FString Message;
};

class CODETAVERN_API FTavernScriptParser
{
public:
    // Bounded synchronous compilation, before any world command is issued.
    static constexpr int32 MaxSourceLength = 65536;
    static constexpr int32 MaxInstructions = 4096;
    static constexpr int32 MaxIdentifierLength = 64;
    static constexpr int32 MaxBlockDepth = 16;
    static constexpr int32 MaxFunctions = 64;
    static constexpr int32 MaxParameters = 16;
    static bool Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error);
    static bool Parse(const FString& Source, TArray<FTavernInstruction>& Out,
        TArray<FTavernFunction>& Functions, FTavernParseError& Error);
    static bool Parse(const FString& Source, TArray<FTavernInstruction>& Out,
        TArray<FTavernFunction>& Functions, FTavernParseError& Error, const FTavernCommandCatalog& Commands);
};
