#include "TavernScriptParser.h"
#include "String/LexFromString.h"

namespace TavernSyntax
{
enum class EToken { End, Newline, Identifier, Number, Left, Right, Comma, Invalid };
struct FToken
{
    EToken Kind = EToken::End;
    FString Text;
    int32 Line = 1;
};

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
        else if (FChar::IsAlpha(C) || C == '_')
        {
            while (FChar::IsAlnum(At()) || At() == '_') ++Position;
            Token.Kind = EToken::Identifier;
        }
        else if (Digit(C) || C == '+' || C == '-' || C == '.')
        {
            // Decimal literal: [+-]?(digits[.digits?]?|.digits).
            Position = Start;
            if (At() == '+' || At() == '-') ++Position;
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
    TCHAR At() const { return Position < Source.Len() ? Source[Position] : 0; }
    const FString& Source;
    int32 Position = 0;
    int32 Line = 1;
};
}

bool FTavernScriptParser::Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error)
{
    using namespace TavernSyntax;
    Out.Reset();
    Error = {};
    auto Fail = [&](int32 Line, const TCHAR* Message)
    {
        Error.Line = Line;
        Error.Message = Message;
        Out.Reset();
        return false;
    };
    if (Source.Len() > MaxSourceLength) return Fail(1, TEXT("Source exceeds 65536 characters."));
    // FString may contain embedded NUL; never silently ignore the remainder.
    int32 SourceLine = 1;
    for (int32 I = 0; I < Source.Len(); ++I)
    {
        if (Source[I] == 0) return Fail(SourceLine, TEXT("Embedded NUL is not allowed."));
        if (Source[I] == '\r' || (Source[I] == '\n' && (I == 0 || Source[I - 1] != '\r')))
            ++SourceLine;
    }
    FLexer Lexer(Source);
    FToken Token = Lexer.Next();
    while (Token.Kind != EToken::End)
    {
        if (Token.Kind == EToken::Newline) { Token = Lexer.Next(); continue; }
        FTavernInstruction Instruction;
        Instruction.Line = Token.Line;
        // FString comparison operators ignore case; language keywords must not.
        if (Token.Kind != EToken::Identifier || !Token.Text.Equals(TEXT("move"), ESearchCase::CaseSensitive))
            return Fail(Token.Line, TEXT("Expected move(x, y)."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Left) return Fail(Token.Line, TEXT("Expected '('."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Number || !LexTryParseString(Instruction.X, *Token.Text) || !FMath::IsFinite(Instruction.X))
            return Fail(Token.Line, TEXT("Expected a finite decimal x coordinate."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Comma) return Fail(Token.Line, TEXT("Expected ','."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Number || !LexTryParseString(Instruction.Y, *Token.Text) || !FMath::IsFinite(Instruction.Y))
            return Fail(Token.Line, TEXT("Expected a finite decimal y coordinate."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Right) return Fail(Token.Line, TEXT("Expected ')'."));
        Token = Lexer.Next();
        if (Token.Kind != EToken::Newline && Token.Kind != EToken::End)
            return Fail(Token.Line, TEXT("Expected end of line."));
        Out.Add(Instruction);
    }
    return true;
}
