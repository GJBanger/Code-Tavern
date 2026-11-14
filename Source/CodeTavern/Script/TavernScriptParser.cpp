#include "TavernScriptParser.h"
#include "String/LexFromString.h"

namespace TavernSyntax
{
enum class EToken { End, Newline, Identifier, Number, Left, Right, Comma, Equal, Plus, Minus, Star, Slash, Invalid };
struct FToken { EToken Kind = EToken::End; FString Text; int32 Line = 1; };

class FLexer
{
public:
    explicit FLexer(const FString& In) : Source(In) {}
    FToken Next()
    {
        while (At() == ' ' || At() == '\t') ++Position;
        FToken Token;
        Token.Line = Line;
        const int32 Start = Position;
        const TCHAR C = At();
        if (!C) return Token;
        ++Position;
        if (C == '\r' || C == '\n')
        {
            if (C == '\r' && At() == '\n') ++Position;
            ++Line;
            Token.Kind = EToken::Newline;
        }
        else if (C == '(') Token.Kind = EToken::Left;
        else if (C == ')') Token.Kind = EToken::Right;
        else if (C == ',') Token.Kind = EToken::Comma;
        else if (C == '=') Token.Kind = EToken::Equal;
        else if (C == '+') Token.Kind = EToken::Plus;
        else if (C == '-') Token.Kind = EToken::Minus;
        else if (C == '*') Token.Kind = EToken::Star;
        else if (C == '/') Token.Kind = EToken::Slash;
        else if (Alpha(C) || C == '_')
        {
            while (Alpha(At()) || Digit(At()) || At() == '_') ++Position;
            Token.Kind = EToken::Identifier;
        }
        else if (Digit(C) || C == '.')
        {
            Position = Start;
            int32 Digits = 0;
            while (Digit(At())) { ++Position; ++Digits; }
            if (At() == '.')
            {
                ++Position;
                while (Digit(At())) { ++Position; ++Digits; }
            }
            Token.Kind = Digits > 0 ? EToken::Number : EToken::Invalid;
        }
        else Token.Kind = EToken::Invalid;
        Token.Text = Source.Mid(Start, Position - Start);
        return Token;
    }
private:
    static bool Digit(TCHAR C) { return C >= '0' && C <= '9'; }
    static bool Alpha(TCHAR C) { return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z'); }
    TCHAR At() const { return Position < Source.Len() ? Source[Position] : 0; }
    const FString& Source;
    int32 Position = 0;
    int32 Line = 1;
};

class FParser
{
public:
    FParser(const FString& Source, FTavernParseError& InError) : Lexer(Source), Error(InError) { Advance(); }
    bool Parse(TArray<FTavernInstruction>& Out)
    {
        while (Token.Kind != EToken::End)
        {
            if (Token.Kind == EToken::Newline) { Advance(); continue; }
            FTavernInstruction Instruction;
            Instruction.Line = Token.Line;
            if (Token.Kind != EToken::Identifier || Token.Text.Len() > FTavernScriptParser::MaxIdentifierLength)
                return Fail(TEXT("Expected command or variable name (maximum 64 characters)."));
            const FString Name = Token.Text;
            Advance();
            if (Name.Equals(TEXT("move"), ESearchCase::CaseSensitive))
            {
                if (!Consume(EToken::Left, TEXT("Expected '(' after move."))) return false;
                if (!Expression(Instruction.X, 0)) return false;
                if (!Consume(EToken::Comma, TEXT("Expected ','."))) return false;
                if (!Expression(Instruction.Y, 0)) return false;
                if (!Consume(EToken::Right, TEXT("Expected ')'."))) return false;
            }
            else
            {
                if (Reserved(Name)) return Fail(TEXT("Reserved name cannot be assigned."));
                Instruction.Opcode = ETavernOpcode::Assign;
                Instruction.Variable = Name;
                if (!Consume(EToken::Equal, TEXT("Expected '='; only lowercase move is a command."))) return false;
                if (!Expression(Instruction.X, 0)) return false;
            }
            if (Token.Kind != EToken::Newline && Token.Kind != EToken::End) return Fail(TEXT("Expected end of line."));
            if (Out.Num() >= FTavernScriptParser::MaxInstructions) return Fail(TEXT("Instruction limit exceeded (4096)."));
            Out.Add(MoveTemp(Instruction));
        }
        return true;
    }
private:
    static bool Reserved(const FString& Name)
    {
        const TCHAR* Names[] = { TEXT("if"), TEXT("else"), TEXT("while"), TEXT("for"), TEXT("def"), TEXT("import"),
            TEXT("True"), TEXT("False"), TEXT("None"), TEXT("nan"), TEXT("inf") };
        for (const TCHAR* Word : Names)
            if (Name.Equals(Word, ESearchCase::CaseSensitive)) return true;
        return false;
    }
    void Advance() { Token = Lexer.Next(); }
    bool Fail(const TCHAR* Message) { Error.Line = Token.Line; Error.Message = Message; return false; }
    bool Consume(EToken Kind, const TCHAR* Message)
    {
        if (Token.Kind != Kind) return Fail(Message);
        Advance();
        return true;
    }
    bool Emit(FTavernExpression& Out, ETavernExpressionOp Op, double Number = 0, const FString& Name = FString())
    {
        if (Out.Terms.Num() >= FTavernExpression::MaxTerms) return Fail(TEXT("Expression limit exceeded (128 terms)."));
        Out.Terms.Add({Op, Number, Name});
        return true;
    }
    // Precedence climbing emits postfix terms; recursion depth is bounded before descent.
    bool Expression(FTavernExpression& Out, int32 Depth, int32 MinimumPrecedence = 0)
    {
        if (Depth >= FTavernExpression::MaxDepth) return Fail(TEXT("Expression nesting limit exceeded (32)."));
        if (Token.Kind == EToken::Plus || Token.Kind == EToken::Minus)
        {
            const bool Negative = Token.Kind == EToken::Minus;
            Advance();
            if (!Expression(Out, Depth + 1, 3) || !Emit(Out, Negative ? ETavernExpressionOp::Negative : ETavernExpressionOp::Positive)) return false;
        }
        else if (Token.Kind == EToken::Left)
        {
            Advance();
            if (!Expression(Out, Depth + 1) || !Consume(EToken::Right, TEXT("Expected ')' in expression."))) return false;
        }
        else if (Token.Kind == EToken::Number)
        {
            double Value = 0;
            if (!LexTryParseString(Value, *Token.Text) || !FMath::IsFinite(Value)) return Fail(TEXT("Expected finite decimal literal."));
            if (!Emit(Out, ETavernExpressionOp::Number, Value)) return false;
            Advance();
        }
        else if (Token.Kind == EToken::Identifier)
        {
            if (Token.Text.Len() > FTavernScriptParser::MaxIdentifierLength || Reserved(Token.Text) || Token.Text.Equals(TEXT("move"), ESearchCase::CaseSensitive))
                return Fail(TEXT("Invalid variable name."));
            if (!Emit(Out, ETavernExpressionOp::Variable, 0, Token.Text)) return false;
            Advance();
        }
        else return Fail(TEXT("Expected numeric expression."));
        while (true)
        {
            const EToken Kind = Token.Kind;
            const int32 Precedence = (Kind == EToken::Plus || Kind == EToken::Minus) ? 1 :
                (Kind == EToken::Star || Kind == EToken::Slash) ? 2 : -1;
            if (Precedence < MinimumPrecedence) break;
            Advance();
            if (!Expression(Out, Depth + 1, Precedence + 1)) return false;
            const ETavernExpressionOp Op = Kind == EToken::Plus ? ETavernExpressionOp::Add :
                Kind == EToken::Minus ? ETavernExpressionOp::Subtract :
                Kind == EToken::Star ? ETavernExpressionOp::Multiply : ETavernExpressionOp::Divide;
            if (!Emit(Out, Op)) return false;
        }
        return true;
    }
    FLexer Lexer;
    FToken Token;
    FTavernParseError& Error;
};
}

bool FTavernScriptParser::Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error)
{
    Out.Reset();
    Error = {};
    if (Source.Len() > MaxSourceLength)
    {
        Error.Line = 1;
        Error.Message = TEXT("Source exceeds 65536 characters.");
        return false;
    }
    int32 Line = 1;
    for (int32 I = 0; I < Source.Len(); ++I)
    {
        if (Source[I] == 0)
        {
            Error.Line = Line;
            Error.Message = TEXT("Embedded NUL is not allowed.");
            return false;
        }
        if (Source[I] == '\r' || (Source[I] == '\n' && (I == 0 || Source[I - 1] != '\r'))) ++Line;
    }
    TavernSyntax::FParser Parser(Source, Error);
    if (!Parser.Parse(Out)) { Out.Reset(); return false; }
    return true;
}
