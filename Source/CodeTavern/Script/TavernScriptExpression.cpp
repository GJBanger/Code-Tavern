#include "TavernScriptExpression.h"

bool FTavernScriptEnvironment::Find(const FString& Name, double& Out) const
{
    for (const FVariable& Variable : Variables)
        if (Variable.Name.Equals(Name, ESearchCase::CaseSensitive)) { Out = Variable.Value; return true; }
    return false;
}

bool FTavernScriptEnvironment::Assign(const FString& Name, double Value, FString& Error)
{
    Error.Reset();
    if (!FMath::IsFinite(Value)) { Error = TEXT("Non-finite numeric result."); return false; }
    for (FVariable& Variable : Variables)
        if (Variable.Name.Equals(Name, ESearchCase::CaseSensitive)) { Variable.Value = Value; return true; }
    if (Variables.Num() >= MaxVariables) { Error = TEXT("Variable limit exceeded (64)."); return false; }
    Variables.Add({Name, Value});
    return true;
}

bool FTavernScriptEnvironment::Evaluate(const FTavernExpression& Expression, double& Out, FString& Error,
    const FTavernScriptEnvironment* Globals) const
{
    Error.Reset();
    Out = 0;
    TArray<double, TInlineAllocator<FTavernExpression::MaxTerms>> Stack;
    auto Fail = [&](const FString& Message) { Error = Message; return false; };
    if (Expression.Terms.IsEmpty() || Expression.Terms.Num() > FTavernExpression::MaxTerms)
        return Fail(TEXT("Invalid expression complexity."));
    for (const FTavernExpressionTerm& Term : Expression.Terms)
    {
        double Value = 0;
        switch (Term.Op)
        {
        case ETavernExpressionOp::Number: Value = Term.Number; break;
        case ETavernExpressionOp::Variable:
            if (!Find(Term.Name, Value) && !(Globals && Globals->Find(Term.Name, Value)))
                return Fail(FString::Printf(TEXT("Unknown variable: %s"), *Term.Name));
            break;
        case ETavernExpressionOp::Positive:
        case ETavernExpressionOp::Negative:
            if (Stack.IsEmpty()) return Fail(TEXT("Invalid unary expression."));
            Value = Stack.Pop(EAllowShrinking::No);
            if (Term.Op == ETavernExpressionOp::Negative) Value = -Value;
            break;
        default:
        {
            if (Stack.Num() < 2) return Fail(TEXT("Invalid binary expression."));
            const double Right = Stack.Pop(EAllowShrinking::No);
            const double Left = Stack.Pop(EAllowShrinking::No);
            switch (Term.Op)
            {
            case ETavernExpressionOp::Add: Value = Left + Right; break;
            case ETavernExpressionOp::Subtract: Value = Left - Right; break;
            case ETavernExpressionOp::Multiply: Value = Left * Right; break;
            case ETavernExpressionOp::Equal: Value = Left == Right ? 1 : 0; break;
            case ETavernExpressionOp::NotEqual: Value = Left != Right ? 1 : 0; break;
            case ETavernExpressionOp::Less: Value = Left < Right ? 1 : 0; break;
            case ETavernExpressionOp::LessEqual: Value = Left <= Right ? 1 : 0; break;
            case ETavernExpressionOp::Greater: Value = Left > Right ? 1 : 0; break;
            case ETavernExpressionOp::GreaterEqual: Value = Left >= Right ? 1 : 0; break;
            case ETavernExpressionOp::Divide:
                if (Right == 0) return Fail(TEXT("Division by zero."));
                Value = Left / Right;
                break;
            default: return Fail(TEXT("Unsupported expression operation."));
            }
        }
        }
        if (!FMath::IsFinite(Value)) return Fail(TEXT("Non-finite numeric result."));
        Stack.Add(Value);
    }
    if (Stack.Num() != 1) return Fail(TEXT("Invalid expression result."));
    Out = Stack[0];
    return true;
}
