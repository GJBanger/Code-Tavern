#include "TavernScriptParser.h"
#include "String/LexFromString.h"

namespace TavernSyntax
{
    enum class EToken { End, Newline, Identifier, Number, Left, Right, Comma, Equal, Plus, Minus, Star, Slash,
        Colon, EqualEqual, NotEqual, Less, LessEqual, Greater, GreaterEqual, Invalid };
    struct FToken { EToken Kind = EToken::End; FString Text; int32 Line = 1; int32 Indent = 0; };

    class FLexer
    {
    public:
        explicit FLexer(const FString& In) : Source(In) {}
        FToken Next()
        {
            if (bStartLine)
            {
                Indent = 0;
                while (At() == ' ') { ++Position; ++Indent; }
                bStartLine = false;
            }
            while (At() == ' ' || At() == '\t') ++Position;
            FToken Token;
            Token.Line = Line;
            Token.Indent = Indent;
            const int32 Start = Position;
            const TCHAR C = At();
            if (!C) return Token;
            ++Position;
            if (C == '\r' || C == '\n')
            {
                if (C == '\r' && At() == '\n') ++Position;
                ++Line;
                bStartLine = true;
                Token.Kind = EToken::Newline;
            }
            else if (C == '(') Token.Kind = EToken::Left;
            else if (C == ')') Token.Kind = EToken::Right;
            else if (C == ',') Token.Kind = EToken::Comma;
            else if (C == ':') Token.Kind = EToken::Colon;
            else if (C == '=')
            {
                Token.Kind = At() == '=' ? EToken::EqualEqual : EToken::Equal;
                if (At() == '=') ++Position;
            }
            else if (C == '!' && At() == '=') { ++Position; Token.Kind = EToken::NotEqual; }
            else if (C == '<' || C == '>')
            {
                const bool Equal = At() == '=';
                if (Equal) ++Position;
                Token.Kind = C == '<' ? (Equal ? EToken::LessEqual : EToken::Less)
                    : (Equal ? EToken::GreaterEqual : EToken::Greater);
            }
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
        int32 Indent = 0;
        bool bStartLine = true;
    };

    class FParser
    {
    public:
        FParser(const FString& Source, TArray<FTavernFunction>& InFunctions, FTavernParseError& InError,
            const FTavernCommandCatalog& InCommands)
            : Lexer(Source), Error(InError), Functions(InFunctions), Commands(InCommands) { Advance(); }
        bool Parse(TArray<FTavernInstruction>& Out)
        {
            SkipBlankLines();
            if (!Block(Out, 0, 0)) return false;
            // Resolve after parsing every declaration, including forward and recursive calls.
            for (FTavernInstruction& Instruction : Out)
            {
                if (Instruction.Opcode != ETavernOpcode::Call) continue;
                if (const FTavernCommandSignature* Signature = Commands.Find(Instruction.Variable))
                {
                    if (Instruction.Arguments.Num() != Signature->Arguments.Num())
                        return FailAt(Instruction.Line, FString::Printf(TEXT("Wrong argument count for %s: expected %d, got %d."),
                            *Instruction.Variable, Signature->Arguments.Num(), Instruction.Arguments.Num()));
                    Instruction.Opcode = ETavernOpcode::Command;
                    continue;
                }
                for (int32 I = 0; I < Functions.Num(); ++I)
                    if (Functions[I].Name.Equals(Instruction.Variable, ESearchCase::CaseSensitive))
                    {
                        Instruction.FunctionIndex = I;
                        break;
                    }
                if (!Functions.IsValidIndex(Instruction.FunctionIndex))
                    return FailAt(Instruction.Line, FString::Printf(TEXT("Unknown function: %s"), *Instruction.Variable));
                if (Instruction.Arguments.Num() != Functions[Instruction.FunctionIndex].Parameters.Num())
                    return FailAt(Instruction.Line, FString::Printf(TEXT("Wrong argument count for %s: expected %d, got %d."),
                        *Instruction.Variable, Functions[Instruction.FunctionIndex].Parameters.Num(), Instruction.Arguments.Num()));
            }
            return true;
        }
    private:
        bool FailAt(int32 Line, const FString& Message) { Error.Line = Line; Error.Message = Message; return false; }
        bool ValidName(const FToken& Name) const
        {
            const TCHAR* DeclarationKeywords[] = { TEXT("return"), TEXT("global"), TEXT("nonlocal"),
                TEXT("class"), TEXT("break"), TEXT("continue") };
            for (const TCHAR* Word : DeclarationKeywords)
                if (Name.Text.Equals(Word, ESearchCase::CaseSensitive)) return false;
            return Name.Kind == EToken::Identifier && Name.Text.Len() <= FTavernScriptParser::MaxIdentifierLength
                && !Reserved(Name.Text) && !Commands.Find(Name.Text);
        }
        bool Declaration(TArray<FTavernInstruction>& Out, int32 HeaderLine, int32 Depth)
        {
            if (Depth != 0) return FailAt(HeaderLine, TEXT("Function declarations are allowed only at the top level."));
            if (!ValidName(Token)) return Fail(TEXT("Invalid function name; built-in and reserved names cannot be redefined."));
            FTavernFunction Function;
            Function.Name = Token.Text;
            Function.Line = HeaderLine;
            for (const FTavernFunction& Existing : Functions)
                if (Existing.Name.Equals(Function.Name, ESearchCase::CaseSensitive))
                    return FailAt(HeaderLine, FString::Printf(TEXT("Duplicate function declaration: %s"), *Function.Name));
            if (Functions.Num() >= FTavernScriptParser::MaxFunctions) return FailAt(HeaderLine, TEXT("Function limit exceeded (64)."));
            Advance();
            if (!Consume(EToken::Left, TEXT("Expected '(' after function name."))) return false;
            if (Token.Kind != EToken::Right)
            {
                while (true)
                {
                    if (!ValidName(Token)) return Fail(TEXT("Invalid parameter name."));
                    for (const FString& Parameter : Function.Parameters)
                        if (Parameter.Equals(Token.Text, ESearchCase::CaseSensitive)) return Fail(TEXT("Duplicate parameter name."));
                    if (Function.Parameters.Num() >= FTavernScriptParser::MaxParameters) return Fail(TEXT("Parameter limit exceeded (16)."));
                    Function.Parameters.Add(Token.Text);
                    Advance();
                    if (Token.Kind != EToken::Comma) break;
                    Advance();
                }
            }
            if (!Consume(EToken::Right, TEXT("Expected ')' after parameters."))
                || !Consume(EToken::Colon, TEXT("Expected ':' after function declaration.")) || !EndLine()) return false;
            const int32 Skip = Out.Num();
            FTavernInstruction Jump;
            Jump.Opcode = ETavernOpcode::Jump;
            Jump.Line = HeaderLine;
            if (!Add(Out, MoveTemp(Jump))) return false;
            Function.Entry = Out.Num();
            const int32 Index = Functions.Add(MoveTemp(Function));
            FTavernInstruction Enter;
            Enter.Opcode = ETavernOpcode::FunctionEnter;
            Enter.FunctionIndex = Index;
            Enter.Line = HeaderLine;
            if (!Add(Out, MoveTemp(Enter)) || !Body(Out, 4, 1, HeaderLine)) return false;
            Functions[Index].Exit = Out.Num();
            FTavernInstruction Exit;
            Exit.Opcode = ETavernOpcode::FunctionExit;
            Exit.FunctionIndex = Index;
            Exit.Line = HeaderLine;
            if (!Add(Out, MoveTemp(Exit))) return false;
            Out[Skip].JumpTarget = Out.Num();
            return true;
        }
        void SkipBlankLines() { while (Token.Kind == EToken::Newline) Advance(); }
        bool EndLine()
        {
            if (Token.Kind != EToken::Newline && Token.Kind != EToken::End) return Fail(TEXT("Expected end of line."));
            SkipBlankLines();
            return true;
        }
        bool Add(TArray<FTavernInstruction>& Out, FTavernInstruction Instruction)
        {
            if (Out.Num() >= FTavernScriptParser::MaxInstructions) return Fail(TEXT("Instruction limit exceeded (4096)."));
            Out.Add(MoveTemp(Instruction));
            return true;
        }
        bool Body(TArray<FTavernInstruction>& Out, int32 Indent, int32 Depth, int32 HeaderLine)
        {
            if (Token.Kind == EToken::End || Token.Indent < Indent)
            {
                Error.Line = HeaderLine;
                Error.Message = TEXT("Expected a non-empty indented block.");
                return false;
            }
            return Block(Out, Indent, Depth);
        }
        bool Block(TArray<FTavernInstruction>& Out, int32 Indent, int32 Depth)
        {
            while (Token.Kind != EToken::End && Token.Indent >= Indent)
            {
                if (Token.Indent != Indent) return Fail(TEXT("Unexpected indentation; expected a step of 4 spaces."));
                FTavernInstruction Instruction;
                Instruction.Line = Token.Line;
                if (Token.Kind != EToken::Identifier || Token.Text.Len() > FTavernScriptParser::MaxIdentifierLength)
                    return Fail(TEXT("Expected command or variable name (maximum 64 characters)."));
                const FString Name = Token.Text;
                Advance();
                if (Name.Equals(TEXT("def"), ESearchCase::CaseSensitive))
                {
                    if (!Declaration(Out, Instruction.Line, Depth)) return false;
                    continue;
                }
                const bool bWhile = Name.Equals(TEXT("while"), ESearchCase::CaseSensitive);
                if (bWhile || Name.Equals(TEXT("if"), ESearchCase::CaseSensitive))
                {
                    if (Depth >= FTavernScriptParser::MaxBlockDepth) return Fail(TEXT("Block nesting limit exceeded (16)."));
                    Instruction.Opcode = ETavernOpcode::JumpIfFalse;
                    if (!Expression(Instruction.X, 0) || !Consume(EToken::Colon,
                        bWhile ? TEXT("Expected ':' after while condition.") : TEXT("Expected ':' after if condition.")) || !EndLine()) return false;
                    const int32 Branch = Out.Num();
                    const int32 HeaderLine = Instruction.Line;
                    if (!Add(Out, MoveTemp(Instruction)) || !Body(Out, Indent + 4, Depth + 1, HeaderLine)) return false;
                    if (bWhile)
                    {
                        FTavernInstruction BackEdge;
                        BackEdge.Opcode = ETavernOpcode::Jump;
                        BackEdge.Line = HeaderLine;
                        BackEdge.JumpTarget = Branch;
                        if (!Add(Out, MoveTemp(BackEdge))) return false;
                        Out[Branch].JumpTarget = Out.Num();
                        continue;
                    }
                    if (Token.Kind == EToken::Identifier && Token.Indent == Indent && Token.Text.Equals(TEXT("else"), ESearchCase::CaseSensitive))
                    {
                        FTavernInstruction Jump;
                        Jump.Opcode = ETavernOpcode::Jump;
                        Jump.Line = Token.Line;
                        const int32 ElseLine = Token.Line;
                        Advance();
                        if (!Consume(EToken::Colon, TEXT("Expected ':' after else.")) || !EndLine()) return false;
                        const int32 SkipElse = Out.Num();
                        if (!Add(Out, MoveTemp(Jump))) return false;
                        Out[Branch].JumpTarget = Out.Num();
                        if (!Body(Out, Indent + 4, Depth + 1, ElseLine)) return false;
                        Out[SkipElse].JumpTarget = Out.Num();
                    }
                    else Out[Branch].JumpTarget = Out.Num();
                    continue;
                }
                if (Name.Equals(TEXT("else"), ESearchCase::CaseSensitive)) return Fail(TEXT("else has no matching if at this indentation."));
                {
                    if (Reserved(Name)) return Fail(TEXT("Reserved name cannot be assigned."));
                    Instruction.Variable = Name;
                    if (Token.Kind == EToken::Left || Commands.Find(Name))
                    {
                        Instruction.Opcode = ETavernOpcode::Call;
                        if (!Consume(EToken::Left, TEXT("Expected '(' after command name."))) return false;
                        if (Token.Kind != EToken::Right)
                        {
                            while (true)
                            {
                                if (Instruction.Arguments.Num() >= FTavernScriptParser::MaxParameters) return Fail(TEXT("Argument limit exceeded (16)."));
                                FTavernExpression Argument;
                                if (!Expression(Argument, 0)) return false;
                                Instruction.Arguments.Add(MoveTemp(Argument));
                                if (Token.Kind != EToken::Comma) break;
                                Advance();
                            }
                        }
                        if (!Consume(EToken::Right, TEXT("Expected ')' after arguments."))) return false;
                    }
                    else
                    {
                        Instruction.Opcode = ETavernOpcode::Assign;
                        if (!Consume(EToken::Equal, TEXT("Expected assignment or function call."))) return false;
                        if (!Expression(Instruction.X, 0)) return false;
                    }
                }
                if (!Add(Out, MoveTemp(Instruction)) || !EndLine()) return false;
            }
            return true;
        }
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
            Out.Terms.Add({ Op, Number, Name });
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
                if (Token.Text.Len() > FTavernScriptParser::MaxIdentifierLength || Reserved(Token.Text) || Commands.Find(Token.Text))
                    return Fail(TEXT("Invalid variable name."));
                if (!Emit(Out, ETavernExpressionOp::Variable, 0, Token.Text)) return false;
                Advance();
            }
            else return Fail(TEXT("Expected numeric expression."));
            bool bCompared = false;
            while (true)
            {
                const EToken Kind = Token.Kind;
                const bool Comparison = Kind == EToken::EqualEqual || Kind == EToken::NotEqual || Kind == EToken::Less
                    || Kind == EToken::LessEqual || Kind == EToken::Greater || Kind == EToken::GreaterEqual;
                const int32 Precedence = (Kind == EToken::Plus || Kind == EToken::Minus) ? 1 :
                    (Kind == EToken::Star || Kind == EToken::Slash) ? 2 : Comparison ? 0 : -1;
                if (Precedence < MinimumPrecedence) break;
                if (Comparison && bCompared) return Fail(TEXT("Chained comparisons require explicit parentheses."));
                bCompared |= Comparison;
                Advance();
                if (!Expression(Out, Depth + 1, Precedence + 1)) return false;
                const ETavernExpressionOp Op = Kind == EToken::Plus ? ETavernExpressionOp::Add :
                    Kind == EToken::Minus ? ETavernExpressionOp::Subtract :
                    Kind == EToken::Star ? ETavernExpressionOp::Multiply : Kind == EToken::Slash ? ETavernExpressionOp::Divide :
                    Kind == EToken::EqualEqual ? ETavernExpressionOp::Equal : Kind == EToken::NotEqual ? ETavernExpressionOp::NotEqual :
                    Kind == EToken::Less ? ETavernExpressionOp::Less : Kind == EToken::LessEqual ? ETavernExpressionOp::LessEqual :
                    Kind == EToken::Greater ? ETavernExpressionOp::Greater : ETavernExpressionOp::GreaterEqual;
                if (!Emit(Out, Op)) return false;
            }
            return true;
        }
        FLexer Lexer;
        FToken Token;
        FTavernParseError& Error;
        TArray<FTavernFunction>& Functions;
        const FTavernCommandCatalog& Commands;
    };
}

bool FTavernScriptParser::Parse(const FString& Source, TArray<FTavernInstruction>& Out, FTavernParseError& Error)
{
    TArray<FTavernFunction> Functions;
    return Parse(Source, Out, Functions, Error);
}

bool FTavernScriptParser::Parse(const FString& Source, TArray<FTavernInstruction>& Out,
    TArray<FTavernFunction>& Functions, FTavernParseError& Error)
{
    return Parse(Source, Out, Functions, Error, FTavernCommandCatalog::Defaults());
}

bool FTavernScriptParser::Parse(const FString& Source, TArray<FTavernInstruction>& Out,
    TArray<FTavernFunction>& Functions, FTavernParseError& Error, const FTavernCommandCatalog& Commands)
{
    Out.Reset();
    Functions.Reset();
    Error = {};
    if (Source.Len() > MaxSourceLength)
    {
        Error.Line = 1;
        Error.Message = TEXT("Source exceeds 65536 characters.");
        return false;
    }
    int32 Line = 1;
    bool bLeading = true;
    int32 LeadingSpaces = 0;
    for (int32 I = 0; I < Source.Len(); ++I)
    {
        if (Source[I] == 0)
        {
            Error.Line = Line;
            Error.Message = TEXT("Embedded NUL is not allowed.");
            return false;
        }
        const TCHAR C = Source[I];
        if (bLeading && C == '\t')
        {
            Error.Line = Line;
            Error.Message = TEXT("Tabs are not allowed in indentation; use 4 spaces.");
            return false;
        }
        if (C == '\r' || C == '\n')
        {
            if (C == '\r' || I == 0 || Source[I - 1] != '\r') ++Line;
            bLeading = true;
            LeadingSpaces = 0;
        }
        else if (bLeading && C == ' ') ++LeadingSpaces;
        else if (bLeading)
        {
            if (LeadingSpaces % 4 != 0)
            {
                Error.Line = Line;
                Error.Message = TEXT("Indentation must be a multiple of 4 spaces.");
                return false;
            }
            bLeading = false;
        }
    }
    TavernSyntax::FParser Parser(Source, Functions, Error, Commands);
    if (!Parser.Parse(Out)) { Out.Reset(); Functions.Reset(); return false; }
    return true;
}
