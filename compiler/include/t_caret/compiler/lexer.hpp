#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace t_caret::compiler {

enum class TokenKind {
    EndOfFile,
    Invalid,

    Identifier,
    IntegerLiteral,
    FloatLiteral,
    StringLiteral,
    CharacterLiteral,

    KwAs,
    KwAsync,
    KwAwait,
    KwBool,
    KwBreak,
    KwCase,
    KwChar,
    KwClass,
    KwConst,
    KwContinue,
    KwElse,
    KwEnum,
    KwF32,
    KwF64,
    KwFalse,
    KwFn,
    KwFor,
    KwI8,
    KwI16,
    KwI32,
    KwI64,
    KwIf,
    KwImpl,
    KwImport,
    KwIn,
    KwInterface,
    KwLet,
    KwMatch,
    KwModule,
    KwMut,
    KwNull,
    KwPrivate,
    KwProtected,
    KwPublic,
    KwRef,
    KwReturn,
    KwSafe,
    KwSelf,
    KwShared,
    KwStatic,
    KwString,
    KwStruct,
    KwTrait,
    KwTrue,
    KwU8,
    KwU16,
    KwU32,
    KwU64,
    KwUnique,
    KwUnsafe,
    KwVar,
    KwVoid,
    KwWhile,

    LeftParen,
    RightParen,
    LeftBrace,
    RightBrace,
    LeftBracket,
    RightBracket,
    Comma,
    Dot,
    Colon,
    Semicolon,
    Question,
    At,

    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Ampersand,
    Pipe,
    Caret,
    Tilde,
    Bang,
    Equal,
    Less,
    Greater,

    PlusEqual,
    MinusEqual,
    StarEqual,
    SlashEqual,
    PercentEqual,
    AmpersandEqual,
    PipeEqual,
    CaretEqual,
    EqualEqual,
    BangEqual,
    LessEqual,
    GreaterEqual,
    AndAnd,
    OrOr,
    Arrow,
    FatArrow,
    ColonColon,
    QuestionQuestion,
    QuestionDot,
    ShiftLeft,
    ShiftRight,
};

struct SourcePosition {
    std::size_t offset{};
    std::size_t line{1};
    std::size_t column{1};

    friend constexpr bool operator==(const SourcePosition&, const SourcePosition&) = default;
};

struct SourceSpan {
    SourcePosition begin{};
    SourcePosition end{};

    friend constexpr bool operator==(const SourceSpan&, const SourceSpan&) = default;
};

struct Token {
    TokenKind kind{TokenKind::Invalid};
    std::string lexeme{};
    SourceSpan span{};

    [[nodiscard]] constexpr bool is(TokenKind expected) const noexcept {
        return kind == expected;
    }
};

[[nodiscard]] std::vector<Token> tokenize(std::string_view source);
[[nodiscard]] std::string_view token_kind_name(TokenKind kind) noexcept;

} // namespace t_caret::compiler
