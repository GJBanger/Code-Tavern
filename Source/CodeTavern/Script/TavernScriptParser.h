#pragma once

#include "CoreMinimal.h"

// Keep syntax and instructions independent of actors and navigation.
enum class ETavernOpcode : uint8 { Move };

struct FTavernInstruction
{
    ETavernOpcode Opcode = ETavernOpcode::Move;
    double X = 0;
    double Y = 0;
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
    static bool Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error);
};
