#pragma once

#include "CoreMinimal.h"
#include "TavernScriptExpression.h"

// Keep syntax and instructions independent of actors and navigation.
enum class ETavernOpcode : uint8 { Move, Assign, JumpIfFalse, Jump };

struct FTavernInstruction
{
    ETavernOpcode Opcode = ETavernOpcode::Move;
    FTavernExpression X;
    FTavernExpression Y;
    FString Variable;
    int32 Line = 1;
    int32 JumpTarget = INDEX_NONE;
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
    static bool Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error);
};
