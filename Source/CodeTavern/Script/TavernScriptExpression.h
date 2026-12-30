#pragma once

#include "CoreMinimal.h"

enum class ETavernExpressionOp : uint8
{
    Number, Variable, Positive, Negative, Add, Subtract, Multiply, Divide,
    Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual
};

struct FTavernExpressionTerm
{
    ETavernExpressionOp Op = ETavernExpressionOp::Number;
    double Number = 0;
    FString Name;
};

/** Bounded postfix expression: no recursive evaluation or world dependencies. */
struct FTavernExpression
{
    static constexpr int32 MaxTerms = 128;
    static constexpr int32 MaxDepth = 32;
    TArray<FTavernExpressionTerm> Terms;
};

/** Per-run numeric environment. Explicit case-sensitive names, independent of FString operators. */
class CODETAVERN_API FTavernScriptEnvironment
{
public:
    static constexpr int32 MaxVariables = 64;
    void Reset() { Variables.Reset(); }
    bool Find(const FString& Name, double& Out) const;
    bool Assign(const FString& Name, double Value, FString& Error);
    // Only an explicit global fallback; caller frames are never searched.
    bool Evaluate(const FTavernExpression& Expression, double& Out, FString& Error,
        const FTavernScriptEnvironment* Globals = nullptr) const;
private:
    struct FVariable { FString Name; double Value; };
    TArray<FVariable> Variables;
};
